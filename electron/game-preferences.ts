import { memoryChoices, type RepresentativeState, type MemoryKey } from './representative-types';

export function gamePreferences(state: RepresentativeState, accountId: string) {
  const values: Partial<Record<MemoryKey, string>> = {};
  if (state.accountId !== accountId || state.storage !== 'encrypted' || state.learningMode === 'off') return values;
  for (const { key, value } of state.memories) {
    if ((key === 'replyStyle' || key === 'musicGenre') && memoryChoices[key].includes(value)) values[key] = value;
  }
  return values;
}
