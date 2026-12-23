import type { ReactNode } from 'react';

interface Props {
  title: string;
  description?: string;
  actions?: ReactNode;
  eyebrow?: string;
}

export default function PageHeader({ title, description, actions, eyebrow }: Props) {
  return (
    <div className="page-header header-row">
      <div>
        {eyebrow && <div className="small text-cyan" style={{ marginBottom: 4 }}>{eyebrow}</div>}
        <h1>{title}</h1>
        {description && <p>{description}</p>}
      </div>
      {actions && <div className="row">{actions}</div>}
    </div>
  );
}
