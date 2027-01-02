import { useEffect, useState } from 'react';
import { memoryChoices, type MemoryKey, type RepresentativeAction, type RepresentativeResult } from '../../electron/representative-types';

export function GamePreferences({ onChat, onLaunch, launching }: { onChat: () => void; onLaunch: () => void; launching: boolean }) {
  const [result, setResult] = useState<RepresentativeResult>();
  const [busy, setBusy] = useState(false);
  const [error, setError] = useState('');
  useEffect(() => {
    let live = true;
    window.launcher?.representative.getState().then(r => { if (live) setResult(r); })
      .catch(() => { if (live) setError('无法读取画像，请重新登录。'); });
    return () => { live = false; };
  }, []);
  async function change(action: RepresentativeAction) {
    if (busy || !window.launcher) return;
    setBusy(true);
    setError('');
    try {
      const r = await window.launcher.representative.update(action);
      if (r.ok) setResult(r);
      else { setError(r.message); setResult(await window.launcher.representative.getState()); }
    } catch { setError('保存失败，请重新打开分身页。'); }
    finally { setBusy(false); }
  }
  const state = result?.ok ? result.state : undefined;
  const enabled = state && state.learningMode !== 'off';
  return <article className="avatar-info-card">
    <div className="avatar-info-heading"><h2>人格录入 · {state && enabled ? '已连接' : '本机'}</h2>
      <p>和 AI 对话共用偏好。修改会清空本次对话和试答，下次启动游戏时生效。关闭也会停止 AI 学习。</p></div>
    {!state ? <p>{(result && !result.ok && result.message) || (window.launcher ? '读取中…' : '请在桌面启动器中使用')}</p>
      : result?.ok && result.temporary ? <p>请先在 AI 对话中退出临时模式。</p>
      : state.storage !== 'encrypted' ? <p>本机加密不可用，长期画像已停用。</p>
      : <fieldset disabled={busy} style={{border:0,padding:0}}>
        <label className="representative-consent"><input type="checkbox" checked={enabled}
          onChange={e => void change({kind:'mode',mode:e.target.checked ? 'read_only' : 'off',expectedRevision:state.revision})}/>使用本机画像</label>
        {enabled && (Object.keys(memoryChoices) as MemoryKey[]).map(key => {
          const current = state.memories.find(m => m.key === key);
          return <label key={key} className="representative-field">{key === 'replyStyle' ? '回复风格' : '音乐偏好'}
            <select value={current?.value ?? ''} onChange={e => {
              const value = e.target.value;
              if (value) void change({kind:'setPreference',key,value,expectedRevision:state.revision});
              else if (current) void change({kind:'forget',id:current.id,expectedRevision:state.revision});
            }}><option value="">未设置</option>{memoryChoices[key].map(v => <option key={v}>{v}</option>)}</select>
          </label>;
        })}
      </fieldset>}
    {error && <p role="alert">{error}</p>}
    <button style={{marginTop:16}} className="play-button" disabled={busy || launching} onClick={onLaunch}>{launching ? '正在启动…' : '捏脸并进入暮光湾'}</button>
    <button className="avatar-chat-button" disabled={busy} onClick={onChat}>在 AI 对话中管理记忆</button>
  </article>;
}
