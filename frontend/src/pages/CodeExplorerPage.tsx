import { useEffect, useState } from 'react';
import { useQuery } from '@tanstack/react-query';
import { api } from '../api/client';
import PageHeader from '../components/PageHeader';
import { EmptyState, ErrorState, LoadingState } from '../components/States';
import CodeViewer from '../ads/CodeViewer';

export default function CodeExplorerPage() {
  const files = useQuery({ queryKey: ['sources'], queryFn: api.sources });
  const [selectedId, setSelectedId] = useState<string>('');

  useEffect(() => {
    if (!files.data?.items.length) return;
    setSelectedId((current) =>
      current && files.data?.items.some((item) => item.id === current)
        ? current
        : files.data?.items[0]?.id ?? '',
    );
  }, [files.data]);

  const source = useQuery({
    queryKey: ['source', selectedId],
    queryFn: () => api.source(selectedId),
    enabled: !!selectedId,
  });

  if (files.isLoading) return <LoadingState label="Loading curated source catalogue…" />;
  if (files.isError) return <ErrorState error={files.error} onRetry={() => files.refetch()} />;
  if (!files.data?.items.length) return <EmptyState title="No curated sources embedded" />;

  const groups = new Map<number, typeof files.data.items>();
  for (const file of files.data.items) {
    const key = file.module_number;
    groups.set(key, [...(groups.get(key) ?? []), file]);
  }
  const groupKeys = [...groups.keys()].sort((a, b) => a - b);

  return (
    <>
      <PageHeader
        eyebrow="Code Explorer"
        title="Curated C++ sources"
        description="Read-only, build-time embedded sources with line-level annotations linking concepts to the simulation engine. Arbitrary file access and source execution are not available."
      />
      <div className="grid grid-2 explorer-layout" style={{ alignItems: 'start' }}>
        <div className="card stack" style={{ gap: 14 }}>
          {groupKeys.map((group) => (
            <div key={group}>
              <div className="small faint" style={{ textTransform: 'uppercase', letterSpacing: '0.08em', marginBottom: 6 }}>
                {group === 0 ? 'Engine & strategies' : `Module ${group}`}
              </div>
              <div className="stack" style={{ gap: 4 }}>
                {groups.get(group)?.map((file) => (
                  <button
                    type="button"
                    key={file.id}
                    className={`op-tab${file.id === selectedId ? ' active' : ''}`}
                    style={{ textAlign: 'left', width: '100%' }}
                    onClick={() => setSelectedId(file.id)}
                    aria-pressed={file.id === selectedId}
                  >
                    <div className="truncate">{file.title}</div>
                    <div className="mono faint" style={{ fontSize: 10 }}>{file.id}</div>
                  </button>
                ))}
              </div>
            </div>
          ))}
        </div>

        <div className="card">
          {source.isLoading && <LoadingState label="Loading source…" />}
          {source.isError && <ErrorState error={source.error} onRetry={() => source.refetch()} />}
          {source.data && (
            <CodeViewer
              source={source.data}
              loading={source.isLoading}
              error={source.isError}
              onRetry={() => source.refetch()}
            />
          )}
        </div>
      </div>
    </>
  );
}
