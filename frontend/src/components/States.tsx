import type { ReactNode } from 'react';
import { AlertCircle, Inbox, TriangleAlert, X } from 'lucide-react';
import { errorMessage } from '../api/client';

export function LoadingState({ label = 'Loading data…' }: { label?: string }) {
  return (
    <div className="state-box" role="status" aria-live="polite">
      <div className="spinner" aria-hidden />
      <h3>{label}</h3>
    </div>
  );
}

export function EmptyState({ title, children }: { title: string; children?: ReactNode }) {
  return (
    <div className="state-box">
      <Inbox size={26} aria-hidden style={{ color: 'var(--faint)', marginBottom: 8 }} />
      <h3>{title}</h3>
      {children && <div className="small">{children}</div>}
    </div>
  );
}

export function ErrorState({ error, onRetry }: { error: unknown; onRetry?: () => void }) {
  return (
    <div className="state-box notice notice-error" role="alert">
      <AlertCircle size={26} aria-hidden style={{ marginBottom: 8 }} />
      <h3>Request failed</h3>
      <p className="small">{errorMessage(error)}</p>
      {onRetry && (
        <button type="button" className="btn" onClick={onRetry}>
          Try again
        </button>
      )}
    </div>
  );
}

export function ConfirmDialog({
  title,
  message,
  confirmLabel = 'Confirm',
  onConfirm,
  onCancel,
}: {
  title: string;
  message: string;
  confirmLabel?: string;
  onConfirm: () => void;
  onCancel: () => void;
}) {
  return (
    <div className="modal-backdrop" role="presentation" onClick={onCancel}>
      <div
        className="card modal"
        role="dialog"
        aria-modal="true"
        aria-label={title}
        onClick={(event) => event.stopPropagation()}
      >
        <div className="card-header">
          <h2 className="card-title">
            <TriangleAlert size={16} aria-hidden style={{ color: 'var(--amber)', marginRight: 8 }} />
            {title}
          </h2>
          <button type="button" className="btn btn-ghost" aria-label="Cancel" onClick={onCancel}>
            <X size={16} aria-hidden />
          </button>
        </div>
        <p className="small muted">{message}</p>
        <div className="form-actions">
          <button type="button" className="btn" onClick={onCancel}>Cancel</button>
          <button type="button" className="btn btn-danger" onClick={onConfirm}>{confirmLabel}</button>
        </div>
      </div>
    </div>
  );
}
