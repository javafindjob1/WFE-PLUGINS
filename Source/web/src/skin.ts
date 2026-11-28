import type { AppSkin } from './types'

export const skins: AppSkin[] = ['ember', 'frost', 'crimson', 'jade']

export function normalizeSkin(value: unknown): AppSkin {
  return value === 'frost' || value === 'crimson' || value === 'jade'
    ? value
    : 'ember'
}

export function setSkin(value: unknown) {
  document.documentElement.dataset.skin = normalizeSkin(value)
}
