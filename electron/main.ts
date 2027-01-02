import { gamePreferences } from './game-preferences';
import { app, BrowserWindow, ipcMain, IpcMainEvent, IpcMainInvokeEvent, screen, session, safeStorage } from 'electron';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { spawn, type ChildProcess } from 'node:child_process';
import fs from 'node:fs';
import { randomUUID } from 'node:crypto';
import { AccountStore, BasicQuestionnaire, PublicUser } from './auth-service';
import { AiChatService } from './ai-service';
import { initializeLogger, logError, logEvent } from './logger';
import { waitForServiceHealth } from './service-health';
import { RequestEpoch } from './request-epoch';
import { RepresentativeStore } from './representative-store';
import { runPrivateSimulation, runRepresentativeChat, type RepresentativeChatInput } from './representative-chat';
import type { SimulationInput } from './simulation-types';
import type { ContinuationAction, RepresentativeAction, RepresentativeResult, RepresentativeState, SavedContinuation } from './representative-types';

let mainWindow: BrowserWindow | null = null;
let companionWindow: BrowserWindow | null = null;
let accountStore: AccountStore | null = null;
let currentUser: PublicUser | null = null;
const sessionEpoch = new RequestEpoch();
const conversationEpoch = new RequestEpoch();
let aiChatService: AiChatService | null = null;
let representativeStore: RepresentativeStore | null = null;
let isQuitting = false;
let activeGameProcess: ChildProcess | null = null;
let gameLaunchInFlight = false;
type GameLaunchAttempt = {
  services: Set<ChildProcess>;
  game: ChildProcess | null;
  sessionPath?: string;
  cancelled: boolean;
  delivered: boolean;
};
let pendingGameLaunch: GameLaunchAttempt | null = null;

type GameServiceConfig = {
  name: string;
  executablePath: string;
  workingDirectory?: string;
  args?: string[];
  healthUrl: string;
  startupTimeoutMs?: number;
};

// Keep local prototype data stable between `electron .` development runs and
// packaged builds whose productName is different from the npm package name.
// An explicit isolated directory is accepted only by the local smoke harness.
const smokeAutoLaunchEnabled = process.env.ECHO_SMOKE_AUTOLAUNCH === '1';
const requestedSmokeUserData = process.env.ECHO_USER_DATA_DIR;
if (smokeAutoLaunchEnabled && requestedSmokeUserData && path.isAbsolute(requestedSmokeUserData)) {
  app.setPath('userData', requestedSmokeUserData);
} else {
  app.setPath('userData', path.join(app.getPath('appData'), 'echoverse-launcher'));
}
initializeLogger(app.getPath('userData'));
process.on('uncaughtExceptionMonitor', (error) => logError('process.uncaught_exception', error));
process.on('unhandledRejection', (reason) => logError('process.unhandled_rejection', reason));

const hasSingleInstanceLock = app.requestSingleInstanceLock();
if (!hasSingleInstanceLock) {
  app.quit();
} else {
  app.on('second-instance', () => {
    if (app.isReady()) restoreMainWindow();
    else app.once('ready', restoreMainWindow);
  });
}

type GameConfig = {
  contractVersion: '1.0';
  executablePath: string;
  workingDirectory?: string;
  channel?: string;
  authExchangeUrl?: string;
  additionalArgs?: string[];
  services?: GameServiceConfig[];
};

function isStringArray(value: unknown): value is string[] {
  return Array.isArray(value) && value.every((entry) => typeof entry === 'string');
}

function isLocalHealthUrl(value: string) {
  try {
    const url = new URL(value);
    const localHost = url.hostname === '127.0.0.1' || url.hostname === 'localhost';
    return url.protocol === 'http:' && localHost && !url.username && !url.password;
  } catch {
    return false;
  }
}

function isGameServiceConfig(value: unknown): value is GameServiceConfig {
  if (!value || typeof value !== 'object') return false;
  const service = value as Partial<GameServiceConfig>;
  return typeof service.name === 'string'
    && typeof service.executablePath === 'string'
    && typeof service.healthUrl === 'string'
    && isLocalHealthUrl(service.healthUrl)
    && (service.args === undefined || isStringArray(service.args))
    && (service.workingDirectory === undefined || typeof service.workingDirectory === 'string')
    && (service.startupTimeoutMs === undefined
      || (Number.isFinite(service.startupTimeoutMs) && service.startupTimeoutMs >= 1_000 && service.startupTimeoutMs <= 120_000));
}

function readGameConfig(): GameConfig | null {
  const explicitPath = process.env.ECHO_GAME_CONFIG;
  const candidates = [
    explicitPath,
    path.join(app.getPath('userData'), 'game.json'),
    !app.isPackaged ? path.join(app.getAppPath(), 'config', 'game.local.json') : undefined,
  ].filter((value): value is string => Boolean(value));

  for (const configPath of candidates) {
    if (!fs.existsSync(configPath)) continue;
    try {
      const parsed = JSON.parse(fs.readFileSync(configPath, 'utf8')) as GameConfig;
      const validArgs = parsed.additionalArgs === undefined || isStringArray(parsed.additionalArgs);
      const validServices = parsed.services === undefined
        || (Array.isArray(parsed.services) && parsed.services.every(isGameServiceConfig));
      if (parsed.contractVersion === '1.0' && typeof parsed.executablePath === 'string' && validArgs && validServices) return parsed;
    } catch {
      // Continue to the next supported configuration location.
    }
  }

  if (process.env.GAME_EXECUTABLE_PATH) {
    return {
      contractVersion: '1.0',
      executablePath: process.env.GAME_EXECUTABLE_PATH,
      channel: 'development',
    };
  }
  return null;
}

async function isHealthReady(healthUrl: string) {
  const controller = new AbortController();
  const timeout = setTimeout(() => controller.abort(), 1_500);
  try {
    const response = await fetch(healthUrl, { method: 'GET', signal: controller.signal, cache: 'no-store' });
    await response.body?.cancel();
    return response.ok;
  } catch {
    return false;
  } finally {
    clearTimeout(timeout);
  }
}

async function startGameServices(config: GameConfig) {
  const attempt = pendingGameLaunch;
  const started: ChildProcess[] = [];
  try {
    for (const service of config.services ?? []) {
      if (attempt?.cancelled || isQuitting) throw new Error('游戏启动已取消。');
      if (await isHealthReady(service.healthUrl)) {
        logEvent('info', 'game.service_already_ready', { name: service.name });
        continue;
      }
      if (!fs.existsSync(service.executablePath)) throw new Error(`服务程序不存在：${service.name}`);
      if (service.workingDirectory && !fs.existsSync(service.workingDirectory)) throw new Error(`服务目录不存在：${service.name}`);
      if (attempt?.cancelled || isQuitting) throw new Error('游戏启动已取消。');

      const child = spawn(service.executablePath, service.args ?? [], {
        cwd: service.workingDirectory || path.dirname(service.executablePath),
        detached: false,
        stdio: 'ignore',
        windowsHide: true,
      });
      // Register ownership immediately, before any await: before-quit cannot
      // rely on async startup/health callbacks running after app termination.
      started.push(child);
      attempt?.services.add(child);
      await new Promise<void>((resolve, reject) => {
        child.once('spawn', resolve);
        child.once('error', reject);
      });
      const ready = await waitForServiceHealth(child, service.healthUrl, service.startupTimeoutMs ?? 30_000);
      if (!ready) throw new Error(`服务启动超时：${service.name}`);
      logEvent('info', 'game.service_started', { name: service.name });
    }
    return started;
  } catch (error) {
    stopGameServices(started);
    throw error;
  }
}

function stopGameServices(processes: ChildProcess[]) {
  for (const process of processes) {
    if (process.exitCode === null && !process.killed) process.kill();
  }
}

function cancelGameLaunchAttempt(attempt: GameLaunchAttempt | null) {
  if (!attempt || attempt.delivered) return;
  attempt.cancelled = true;
  const game = attempt.game;
  attempt.game = null;
  if (game && game.exitCode === null && !game.killed) game.kill();
  if (attempt.services.size) stopGameServices([...attempt.services]);
  attempt.services.clear();
  if (attempt.sessionPath) {
    removeSessionFile(attempt.sessionPath);
    attempt.sessionPath = undefined;
  }
}

async function launchConfiguredGame(user: PublicUser, studio = false) {
  if (gameLaunchInFlight) return { ok: false, message: '游戏正在启动，请稍候。' };
  gameLaunchInFlight = true;
  const attempt: GameLaunchAttempt = {
    services: new Set(), game: null, cancelled: false, delivered: false,
  };
  pendingGameLaunch = attempt;
  try {
    return await launchGameOnce(user, attempt, studio);
  } finally {
    cancelGameLaunchAttempt(attempt);
    if (pendingGameLaunch === attempt) pendingGameLaunch = null;
    gameLaunchInFlight = false;
  }
}

async function launchGameOnce(user: PublicUser, attempt: GameLaunchAttempt, studio: boolean) {
  if (activeGameProcess && activeGameProcess.exitCode === null && !activeGameProcess.killed) {
    return { ok: false, message: '游戏已经在运行。' };
  }
  const epoch = sessionEpoch.capture();
  if (!isCurrentSession(epoch, user.id)) return expiredSessionResult();

  const config = readGameConfig();
  if (!config) {
    return {
      ok: false,
      message: '尚未配置游戏。复制 config/game.example.json 为 config/game.local.json，并填写 UE5 程序路径。',
    };
  }

  if (!fs.existsSync(config.executablePath)) {
    return { ok: false, message: '配置的游戏程序不存在，请检查 executablePath。' };
  }

  let startedServices: ChildProcess[] = [];
  try {
    startedServices = await startGameServices(config);
    for (const service of startedServices) attempt.services.add(service);
  } catch (error) {
    stopGameServices(startedServices);
    if (!isCurrentSession(epoch, user.id) || attempt.cancelled) return expiredSessionResult();
    logError('game.service_start_failed', error, { channel: config.channel || 'development' });
    return { ok: false, message: error instanceof Error ? error.message : '游戏服务启动失败。' };
  }
  if (!isCurrentSession(epoch, user.id) || attempt.cancelled) {
    cancelGameLaunchAttempt(attempt);
    return expiredSessionResult();
  }

  let sessionPath: string | undefined;
  try {
    const valid = () => isCurrentSession(epoch, user.id) && !attempt.cancelled;
    const store = representativeStore;
    const state = await store?.getState(user.id, valid);
    if (!valid()) { stopGameServices(startedServices); return expiredSessionResult(); }
    const preferences = state && !store?.isTemporary(user.id) && !store?.isLearningPaused(user.id)
      ? gamePreferences(state, user.id) : {};
    const session = writeLaunchSession(user, config, preferences);
    sessionPath = session.sessionPath;
    attempt.sessionPath = sessionPath;
    const launchId = session.launchId;
    const activeSessionPath = sessionPath;
    const args = [
      ...(config.additionalArgs ?? []),
      ...(studio ? ['-CharacterStudio'] : []),
      `-LauncherSessionFile=${sessionPath}`,
      `-LauncherContractVersion=${config.contractVersion}`,
      `-LauncherLaunchId=${launchId}`,
    ];
    const child = spawn(config.executablePath, args, {
      cwd: config.workingDirectory || path.dirname(config.executablePath),
      detached: true,
      stdio: 'ignore',
      windowsHide: false,
    });
    attempt.game = child;
    await new Promise<void>((resolve, reject) => {
      child.once('spawn', resolve);
      child.once('error', reject);
    });
    if (!isCurrentSession(epoch, user.id) || attempt.cancelled) {
      // Only this just-created game and the services owned by this attempt are
      // cancelled. An already-running game/service is never included here.
      cancelGameLaunchAttempt(attempt);
      return expiredSessionResult();
    }
    activeGameProcess = child;
    child.once('exit', (code, signal) => {
      logEvent('info', 'game.exited', { code, signal });
      removeSessionFile(activeSessionPath);
      stopGameServices(startedServices);
      if (activeGameProcess === child) activeGameProcess = null;
    });
    child.unref();
    attempt.delivered = true;
    if (pendingGameLaunch === attempt) pendingGameLaunch = null;
    logEvent('info', 'game.launched', { launchId, channel: config.channel || 'development' });
    return { ok: true, message: '游戏已启动。', launchId };
  } catch (error) {
    logError('game.launch_failed', error, { channel: config.channel || 'development' });
    if (sessionPath) removeSessionFile(sessionPath);
    stopGameServices(startedServices);
    return { ok: false, message: '游戏启动失败，请稍后重试。' };
  }
}

async function runPackagedSmokeAutoLaunch() {
  if (!smokeAutoLaunchEnabled || !accountStore) return;
  const email = process.env.ECHO_SMOKE_EMAIL || '';
  const password = process.env.ECHO_SMOKE_PASSWORD || '';
  const resultPathValue = process.env.ECHO_SMOKE_RESULT_PATH || '';
  const userDataRoot = path.resolve(app.getPath('userData'));
  const resultPath = resultPathValue ? path.resolve(resultPathValue) : '';
  const resultPathAllowed = resultPath.startsWith(`${userDataRoot}${path.sep}`);

  try {
    currentUser = await accountStore.login(email, password);
    const result = await launchConfiguredGame(currentUser);
    if (resultPathAllowed) fs.writeFileSync(resultPath, `${JSON.stringify(result)}\n`, { encoding: 'utf8', mode: 0o600 });
    logEvent(result.ok ? 'info' : 'error', 'smoke.game_launch_result', { ok: result.ok, message: result.message });

    const autoQuitMs = Math.min(120_000, Math.max(5_000, Number(process.env.ECHO_SMOKE_AUTOQUIT_MS) || 45_000));
    setTimeout(() => {
      if (activeGameProcess && activeGameProcess.exitCode === null) activeGameProcess.kill();
      setTimeout(() => app.quit(), 1_500);
    }, autoQuitMs);
  } catch (error) {
    const result = { ok: false, message: error instanceof Error ? error.message : '冒烟测试登录失败。' };
    if (resultPathAllowed) fs.writeFileSync(resultPath, `${JSON.stringify(result)}\n`, { encoding: 'utf8', mode: 0o600 });
    logError('smoke.game_launch_failed', error);
    setTimeout(() => app.quit(), 1_000);
  }
}

function writeLaunchSession(user: PublicUser, config: GameConfig, preferences: ReturnType<typeof gamePreferences>) {
  const launchId = randomUUID();
  const sessionDirectory = path.join(app.getPath('userData'), 'sessions');
  fs.mkdirSync(sessionDirectory, { recursive: true });
  const sessionPath = path.join(sessionDirectory, `${launchId}.json`);
  const issuedAt = new Date();
  const expiresAt = new Date(issuedAt.getTime() + 10 * 60 * 1000);

  const session = {
    contractVersion: '1.0',
    launchId,
    issuedAt: issuedAt.toISOString(),
    expiresAt: expiresAt.toISOString(),
    launcher: {
      version: app.getVersion(),
      platform: process.platform,
      locale: app.getLocale() || 'zh-CN',
    },
    preferences,
    account: {
      accountId: user.id,
      displayName: user.displayName,
    },
    agent: {
      agentId: user.aiAgent.agentId,
      status: user.aiAgent.status,
      profileVersion: user.aiAgent.profileVersion,
      baseModelId: user.aiAgent.modelAssignment.baseModelId,
    },
    auth: {
      ticket: `prototype_${randomUUID()}`,
      ticketType: 'prototype-local',
      exchangeUrl: config.authExchangeUrl || null,
    },
    game: {
      channel: config.channel || 'development',
    },
  };

  fs.writeFileSync(sessionPath, JSON.stringify(session, null, 2), { encoding: 'utf8', mode: 0o600 });
  return { launchId, sessionPath };
}

function removeSessionFile(sessionPath: string) {
  try {
    fs.rmSync(sessionPath, { force: true });
  } catch {
    // Session files expire quickly; failure to remove is non-fatal.
  }
}

function cleanupExpiredSessionFiles() {
  const directory = path.join(app.getPath('userData'), 'sessions');
  if (!fs.existsSync(directory)) return;
  for (const entry of fs.readdirSync(directory, { withFileTypes: true })) {
    if (!entry.isFile() || !entry.name.endsWith('.json')) continue;
    const sessionPath = path.join(directory, entry.name);
    try {
      const value = JSON.parse(fs.readFileSync(sessionPath, 'utf8')) as { expiresAt?: string };
      const expiresAt = value.expiresAt ? new Date(value.expiresAt).getTime() : Number.NaN;
      if (!Number.isFinite(expiresAt) || expiresAt <= Date.now()) removeSessionFile(sessionPath);
    } catch {
      removeSessionFile(sessionPath);
    }
  }
}

function getDevServerUrl() {
  const value = process.env.VITE_DEV_SERVER_URL;
  if (!value) return null;
  const url = new URL(value);
  const localHost = url.hostname === '127.0.0.1' || url.hostname === 'localhost';
  if (url.protocol !== 'http:' || !localHost) throw new Error('开发服务器只允许使用本机 HTTP 地址。');
  return url;
}

function isTrustedRendererUrl(value: string) {
  try {
    const url = new URL(value);
    const devUrl = getDevServerUrl();
    if (devUrl) return url.origin === devUrl.origin;
    if (url.protocol !== 'file:') return false;
    const expected = path.resolve(__dirname, '..', 'dist', 'index.html');
    return path.resolve(fileURLToPath(url)) === expected;
  } catch {
    return false;
  }
}

function assertTrustedSender(event: IpcMainInvokeEvent) {
  const frame = event.senderFrame;
  const trustedFrame = frame && frame === event.sender.mainFrame && isTrustedRendererUrl(frame.url);
  if (!mainWindow || event.sender !== mainWindow.webContents || !trustedFrame) throw new Error('不受信任的请求来源。');
}

function assertAppWindowSender(event: IpcMainInvokeEvent) {
  const trusted = event.sender === mainWindow?.webContents || event.sender === companionWindow?.webContents;
  const frame = event.senderFrame;
  if (!trusted || !frame || frame !== event.sender.mainFrame || !isTrustedRendererUrl(frame.url)) throw new Error('不受信任的请求来源。');
}

function isTrustedWindowEvent(event: IpcMainEvent, expectedWindow: BrowserWindow | null) {
  const frame = event.senderFrame;
  if (!expectedWindow || event.sender !== expectedWindow.webContents || !frame || frame !== event.sender.mainFrame || !isTrustedRendererUrl(frame.url)) {
    logEvent('warn', 'ipc.window_event_rejected');
    return false;
  }
  return true;
}

function configureWindowSecurity(window: BrowserWindow, role: 'main' | 'companion') {
  window.webContents.setWindowOpenHandler(() => ({ action: 'deny' }));
  window.webContents.on('will-navigate', (event, targetUrl) => {
    if (!isTrustedRendererUrl(targetUrl)) event.preventDefault();
  });
  window.webContents.on('will-attach-webview', (event) => event.preventDefault());
  window.webContents.on('did-start-navigation', (details) => {
    // A new document returns to the login screen; never leave its old account active.
    if (role === 'main' && details.isMainFrame && !details.isSameDocument) beginAuthentication();
  });
  window.webContents.on('render-process-gone', (_event, details) => {
    if (role === 'main') beginAuthentication();
    logEvent('error', 'renderer.process_gone', { role, reason: details.reason, exitCode: details.exitCode });
  });
  window.webContents.on('did-fail-load', (_event, errorCode, errorDescription, _validatedUrl, isMainFrame) => {
    if (isMainFrame) logEvent('error', 'renderer.load_failed', { role, errorCode, errorDescription });
  });
}

function companionPosition(width: number, height: number) {
  const referenceBounds = mainWindow?.getBounds();
  const display = referenceBounds
    ? screen.getDisplayMatching(referenceBounds)
    : screen.getPrimaryDisplay();
  const margin = 18;
  return {
    x: Math.round(display.workArea.x + display.workArea.width - width - margin),
    y: Math.round(display.workArea.y + display.workArea.height - height),
  };
}

function loadCompanionPage(window: BrowserWindow) {
  const devUrl = getDevServerUrl();
  if (devUrl) {
    const url = new URL(devUrl.toString());
    url.searchParams.set('mode', 'companion');
    void window.loadURL(url.toString());
  } else {
    void window.loadFile(path.join(__dirname, '..', 'dist', 'index.html'), { query: { mode: 'companion' } });
  }
}

function createCompanionWindow() {
  if (companionWindow && !companionWindow.isDestroyed()) return companionWindow;
  const width = 300;
  const height = 360;
  const position = companionPosition(width, height);
  companionWindow = new BrowserWindow({
    width,
    height,
    x: position.x,
    y: position.y,
    minWidth: width,
    minHeight: height,
    maxWidth: width,
    maxHeight: height,
    frame: false,
    transparent: true,
    backgroundColor: '#00000000',
    alwaysOnTop: true,
    resizable: false,
    skipTaskbar: true,
    hasShadow: false,
    show: false,
    webPreferences: {
      preload: path.join(__dirname, 'preload.js'),
      contextIsolation: true,
      nodeIntegration: false,
      sandbox: true,
      devTools: !app.isPackaged,
    },
  });
  companionWindow.setAlwaysOnTop(true, 'floating');
  configureWindowSecurity(companionWindow, 'companion');
  loadCompanionPage(companionWindow);
  companionWindow.on('closed', () => {
    companionWindow = null;
    if (!isQuitting && mainWindow && !mainWindow.isDestroyed()) {
      mainWindow.show();
      mainWindow.focus();
    }
  });
  return companionWindow;
}

function enterCompanionMode() {
  if (!currentUser) return { ok: false, message: '请先登录账户再进入伴生模式。' };
  const companion = createCompanionWindow();
  const showCompanion = () => {
    mainWindow?.hide();
    companion.show();
    companion.focus();
  };
  if (companion.webContents.isLoading()) companion.once('ready-to-show', showCompanion);
  else showCompanion();
  return { ok: true };
}

function restoreMainWindow() {
  companionWindow?.hide();
  if (!mainWindow || mainWindow.isDestroyed()) createWindow();
  mainWindow?.show();
  mainWindow?.focus();
}

function discardCompanionWindow() {
  // Its renderer only needs a minimal public identity. Destroying the old
  // renderer prevents another account from seeing cached names or preferences.
  const previous = companionWindow;
  companionWindow = null;
  if (previous && !previous.isDestroyed()) previous.destroy();
}

function beginAuthentication() {
  const epoch = sessionEpoch.invalidate();
  conversationEpoch.invalidate();
  aiChatService?.cancelAll();
  representativeStore?.clearSession();
  currentUser = null;
  discardCompanionWindow();
  return epoch;
}

const expiredSessionResult = () => ({ ok: false as const, message: '账户会话已改变，请重新操作。' });

function isCurrentSession(epoch: number, accountId: string) {
  return sessionEpoch.isCurrent(epoch) && currentUser?.id === accountId;
}

function isCurrentConversation(epoch: number, accountId: string, chatEpoch: number) {
  return isCurrentSession(epoch, accountId) && conversationEpoch.isCurrent(chatEpoch);
}

function representativeRuntimeResult(accountId: string, state: RepresentativeState, resumed?: SavedContinuation): RepresentativeResult {
  if (!representativeStore || currentUser?.id !== accountId) return expiredSessionResult();
  const temporary = representativeStore.isTemporary(accountId);
  return {
    ok: true,
    state: temporary ? { ...state, memories: [], continuations: [] } : state,
    learningPaused: representativeStore.isLearningPaused(accountId),
    temporary,
    ...(!temporary && resumed ? { resumed } : {}),
  };
}

function createWindow() {
  mainWindow = new BrowserWindow({
    width: 1440,
    height: 900,
    minWidth: 1120,
    minHeight: 720,
    frame: false,
    backgroundColor: '#080a10',
    show: false,
    webPreferences: {
      preload: path.join(__dirname, 'preload.js'),
      contextIsolation: true,
      nodeIntegration: false,
      sandbox: true,
      devTools: !app.isPackaged,
    },
  });

  configureWindowSecurity(mainWindow, 'main');
  const devUrl = getDevServerUrl();
  if (devUrl) {
    void mainWindow.loadURL(devUrl.toString());
  } else {
    void mainWindow.loadFile(path.join(__dirname, '..', 'dist', 'index.html'));
  }

  mainWindow.once('ready-to-show', () => mainWindow?.show());
  mainWindow.on('closed', () => {
    mainWindow = null;
    if (companionWindow && !companionWindow.isDestroyed()) companionWindow.close();
  });
}

app.whenReady().then(() => {
  if (!hasSingleInstanceLock) return;
  session.defaultSession.setPermissionRequestHandler((_webContents, _permission, callback) => callback(false));
  cleanupExpiredSessionFiles();
  accountStore = new AccountStore(path.join(app.getPath('userData'), 'accounts.json'));
  aiChatService = new AiChatService(app.getPath('userData'), app.isPackaged ? path.dirname(process.execPath) : app.getAppPath());
  representativeStore = new RepresentativeStore(path.join(app.getPath('userData'), 'representative'), {
    available: async () => process.platform === 'win32' && await safeStorage.isAsyncEncryptionAvailable(),
    encrypt: (value) => safeStorage.encryptStringAsync(value),
    decrypt: async (value) => (await safeStorage.decryptStringAsync(value)).result,
  });
  logEvent('info', 'app.ready', { version: app.getVersion(), packaged: app.isPackaged, platform: process.platform });
  createWindow();
  void runPackagedSmokeAutoLaunch();
  app.on('activate', () => {
    if (BrowserWindow.getAllWindows().length === 0) createWindow();
  });
});

app.on('window-all-closed', () => {
  if (process.platform !== 'darwin') app.quit();
});
app.on('before-quit', () => {
  isQuitting = true;
  sessionEpoch.invalidate();
  aiChatService?.cancelAll();
  // Do not stop previously running games/services. Only an uncommitted launch
  // owns resources here, and they must be stopped before the event loop exits.
  cancelGameLaunchAttempt(pendingGameLaunch);
  logEvent('info', 'app.before_quit');
});
app.on('child-process-gone', (_event, details) => {
  logEvent('warn', 'app.child_process_gone', { type: details.type, reason: details.reason, exitCode: details.exitCode });
});

ipcMain.on('window:minimize', (event) => {
  if (!isTrustedWindowEvent(event, mainWindow)) return;
  mainWindow?.minimize();
});
ipcMain.on('window:toggle-maximize', (event) => {
  if (!isTrustedWindowEvent(event, mainWindow)) return;
  if (!mainWindow) return;
  if (mainWindow.isMaximized()) mainWindow.unmaximize();
  else mainWindow.maximize();
});
ipcMain.on('window:close', (event) => {
  if (!isTrustedWindowEvent(event, mainWindow)) return;
  mainWindow?.close();
});
ipcMain.handle('window:enter-companion', (event) => {
  assertTrustedSender(event);
  return enterCompanionMode();
});
ipcMain.on('companion:restore', (event) => {
  if (!isTrustedWindowEvent(event, companionWindow)) return;
  restoreMainWindow();
});
ipcMain.on('companion:quit', (event) => {
  if (!isTrustedWindowEvent(event, companionWindow)) return;
  app.quit();
});
ipcMain.handle('companion:get-state', (event) => {
  assertAppWindowSender(event);
  return currentUser
    ? { displayName: currentUser.displayName, agentStatus: currentUser.aiAgent.status, favoriteColor: currentUser.basicQuestionnaire?.favoriteColor || '薄荷绿' }
    : { displayName: 'Echo', agentStatus: 'WAITING_FOR_PROFILE', favoriteColor: '薄荷绿' };
});

ipcMain.handle('app:get-version', (event) => {
  assertAppWindowSender(event);
  return app.getVersion();
});

ipcMain.handle('auth:register', async (event, input: { displayName: string; email: string; password: string }) => {
  assertTrustedSender(event);
  if (!accountStore) return { ok: false, message: '账户服务尚未准备完成。' };
  const epoch = beginAuthentication();
  try {
    const user = await accountStore.register(input);
    if (!sessionEpoch.isCurrent(epoch)) return expiredSessionResult();
    currentUser = user;
    return { ok: true, user: currentUser };
  } catch (error) {
    if (!sessionEpoch.isCurrent(epoch)) return expiredSessionResult();
    return { ok: false, message: error instanceof Error ? error.message : '注册失败，请稍后重试。' };
  }
});

ipcMain.handle('auth:login', async (event, input: { email: string; password: string }) => {
  assertTrustedSender(event);
  if (!accountStore) return { ok: false, message: '账户服务尚未准备完成。' };
  const epoch = beginAuthentication();
  try {
    const user = await accountStore.login(input?.email, input?.password);
    if (!sessionEpoch.isCurrent(epoch)) return expiredSessionResult();
    currentUser = user;
    return { ok: true, user: currentUser };
  } catch (error) {
    if (!sessionEpoch.isCurrent(epoch)) return expiredSessionResult();
    return { ok: false, message: error instanceof Error ? error.message : '登录失败，请稍后重试。' };
  }
});

ipcMain.handle('auth:logout', (event) => {
  assertTrustedSender(event);
  sessionEpoch.invalidate();
  aiChatService?.cancelAll();
  representativeStore?.clearSession();
  currentUser = null;
  discardCompanionWindow();
  return { ok: true };
});

ipcMain.handle('auth:complete-questionnaire', async (event, input: BasicQuestionnaire) => {
  assertTrustedSender(event);
  if (!accountStore || !currentUser) return { ok: false, message: '当前账户会话无效，请重新登录。' };
  const epoch = sessionEpoch.capture();
  const accountId = currentUser.id;
  try {
    const user = await accountStore.completeBasicQuestionnaire(accountId, input);
    if (!sessionEpoch.isCurrent(epoch) || currentUser?.id !== accountId) return expiredSessionResult();
    currentUser = user;
    discardCompanionWindow();
    return { ok: true, user: currentUser };
  } catch (error) {
    if (!isCurrentSession(epoch, accountId)) return expiredSessionResult();
    return { ok: false, message: error instanceof Error ? error.message : '个人资料保存失败，请稍后重试。' };
  }
});

ipcMain.handle('auth:supplement-profile', async (event, input: BasicQuestionnaire) => {
  assertTrustedSender(event);
  if (!accountStore || !currentUser) return { ok: false, message: '当前账户会话无效，请重新登录。' };
  const epoch = sessionEpoch.capture();
  const accountId = currentUser.id;
  try {
    const user = await accountStore.supplementProfile(accountId, input);
    if (!sessionEpoch.isCurrent(epoch) || currentUser?.id !== accountId) return expiredSessionResult();
    currentUser = user;
    discardCompanionWindow();
    return { ok: true, user: currentUser };
  } catch (error) {
    if (!isCurrentSession(epoch, accountId)) return expiredSessionResult();
    return { ok: false, message: error instanceof Error ? error.message : '资料补充失败，请稍后重试。' };
  }
});

ipcMain.handle('ai:get-status', (event) => {
  assertTrustedSender(event);
  return aiChatService?.getStatus() ?? { configured: false, model: 'deepseek-v4-flash', connection: 'unconfigured' };
});

ipcMain.handle('representative:get-state', async (event) => {
  assertTrustedSender(event);
  if (!currentUser || !representativeStore) return { ok: false, message: '请先登录账户。' };
  const epoch = sessionEpoch.capture();
  const accountId = currentUser.id;
  const chatEpoch = conversationEpoch.capture();
  const valid = () => isCurrentConversation(epoch, accountId, chatEpoch);
  try {
    const state = await representativeStore.getState(accountId, valid);
    if (!valid()) return expiredSessionResult();
    return representativeRuntimeResult(accountId, state);
  } catch {
    if (!valid()) return expiredSessionResult();
    return { ok: false, message: '无法读取记忆与隐私设置，请重新登录或检查系统加密服务。' };
  }
});

ipcMain.handle('representative:update', async (event, input: RepresentativeAction) => {
  assertTrustedSender(event);
  if (!currentUser || !representativeStore) return { ok: false, message: '请先登录账户。' };
  const epoch = sessionEpoch.capture();
  const accountId = currentUser.id;
  aiChatService?.cancelAccount(accountId);
  conversationEpoch.invalidate();
  const chatEpoch = conversationEpoch.capture();
  const valid = () => isCurrentConversation(epoch, accountId, chatEpoch);
  try {
    const state = await representativeStore.update(accountId, input, valid);
    if (!valid()) return expiredSessionResult();
    return representativeRuntimeResult(accountId, state);
  } catch (error) {
    if (!valid()) return expiredSessionResult();
    // Never forward filesystem or OS encryption errors containing local paths.
    representativeStore.denyRequests(accountId);
    const message = error instanceof Error && /^(内容已有变化|请选择|这条记忆|系统加密不可用|学习模式无效|操作参数无效|授权参数无效|不支持的记忆操作|隐私设置或账户会话)/.test(error.message)
      ? `${error.message} 云端请求已暂停，请检查设置。` : '设置未完全保存，已暂停云端请求。请重试或检查系统加密服务。';
    return { ok: false, message };
  }
});

ipcMain.handle('representative:continuation', async (event, input: ContinuationAction) => {
  assertTrustedSender(event);
  if (!currentUser || !representativeStore) return { ok: false, message: '请先登录账户。' };
  const epoch = sessionEpoch.capture();
  const accountId = currentUser.id;
  if (input?.kind === 'resume') {
    conversationEpoch.invalidate();
    aiChatService?.cancelAccount(accountId);
  }
  const chatEpoch = conversationEpoch.capture();
  const valid = () => isCurrentConversation(epoch, accountId, chatEpoch);
  try {
    const result = await representativeStore.continuation(accountId, input, valid);
    if (!valid()) return expiredSessionResult();
    return representativeRuntimeResult(accountId, result.state, result.resumed);
  } catch (error) {
    if (!valid()) return expiredSessionResult();
    const message = error instanceof Error && /^(临时对话不能|系统加密不可用|内容已有变化|请填写标题|最多保留|这条待续内容|操作参数无效|隐私设置或账户会话)/.test(error.message)
      ? error.message : '待续内容未完成操作，请重试或检查系统加密服务。';
    return { ok: false, message };
  }
});

ipcMain.handle('ai:chat', async (event, input: RepresentativeChatInput) => {
  assertTrustedSender(event);
  if (!currentUser || !aiChatService || !representativeStore) return { ok: false, message: '当前账户会话或 AI 服务无效，请重新登录。' };
  const epoch = sessionEpoch.capture();
  const accountId = currentUser.id;
  const chatEpoch = conversationEpoch.capture();
  try {
    const result = await runRepresentativeChat(representativeStore, aiChatService, currentUser, input,
      () => isCurrentConversation(epoch, accountId, chatEpoch),
      (status) => { if (isCurrentConversation(epoch, accountId, chatEpoch)) mainWindow?.webContents.send('representative:changed', status); });
    if (!isCurrentConversation(epoch, accountId, chatEpoch)) return expiredSessionResult();
    return { ok: true, ...result };
  } catch (error) {
    if (!isCurrentConversation(epoch, accountId, chatEpoch)) return expiredSessionResult();
    return { ok: false, message: error instanceof Error ? error.message : 'AI 回复生成失败，请稍后重试。' };
  }
});

ipcMain.handle('ai:simulate', async (event, input: SimulationInput) => {
  assertTrustedSender(event);
  if (!currentUser || !aiChatService || !representativeStore) return { ok: false, message: '当前账户会话或 AI 服务无效，请重新登录。' };
  const epoch = sessionEpoch.capture();
  const accountId = currentUser.id;
  const chatEpoch = conversationEpoch.capture();
  try {
    const reply = await runPrivateSimulation(representativeStore, aiChatService, currentUser, input,
      () => isCurrentConversation(epoch, accountId, chatEpoch));
    if (!isCurrentConversation(epoch, accountId, chatEpoch)) return expiredSessionResult();
    return { ok: true, reply };
  } catch (error) {
    if (!isCurrentConversation(epoch, accountId, chatEpoch)) return expiredSessionResult();
    return { ok: false, message: error instanceof Error ? error.message : '私密试答生成失败，请稍后重试。' };
  }
});

ipcMain.handle('ai:cancel', (event, temporary?: boolean) => {
  assertTrustedSender(event);
  if (temporary !== undefined && typeof temporary !== 'boolean') throw new Error('对话模式无效。');
  if (!currentUser) return;
  conversationEpoch.invalidate();
  if (temporary === undefined) representativeStore?.cancelPendingLearning(true);
  else representativeStore?.beginConversation(currentUser.id, temporary);
  aiChatService?.cancelAccount(currentUser.id);
});

ipcMain.handle('game:launch', async (event, studio: unknown) => {
  assertTrustedSender(event);
  if (!currentUser) {
    return { ok: false, message: '当前账户会话无效，请重新登录。' };
  }
  return launchConfiguredGame(currentUser, studio === true);
});
