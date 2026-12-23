import { describe, expect, it } from 'vitest';
import { resolveApiBase } from '../api/client';

describe('resolveApiBase (production backend URL handling)', () => {
  it('falls back to the same-origin dev proxy path when unset or blank', () => {
    expect(resolveApiBase(undefined)).toBe('/api/v1');
    expect(resolveApiBase('')).toBe('/api/v1');
    expect(resolveApiBase('   ')).toBe('/api/v1');
  });

  it('appends /api/v1 to a backend origin and removes trailing slashes', () => {
    expect(resolveApiBase('https://stms-backend.onrender.com')).toBe('https://stms-backend.onrender.com/api/v1');
    expect(resolveApiBase('https://stms-backend.onrender.com/')).toBe('https://stms-backend.onrender.com/api/v1');
    expect(resolveApiBase('  https://stms-backend.onrender.com///  ')).toBe('https://stms-backend.onrender.com/api/v1');
  });

  it('does not duplicate /api/v1 when the full API base is provided', () => {
    expect(resolveApiBase('/api/v1')).toBe('/api/v1');
    expect(resolveApiBase('/api/v1/')).toBe('/api/v1');
    expect(resolveApiBase('https://stms-backend.onrender.com/api/v1')).toBe('https://stms-backend.onrender.com/api/v1');
    expect(resolveApiBase('https://stms-backend.onrender.com/api/v1/')).toBe('https://stms-backend.onrender.com/api/v1');
  });
});
