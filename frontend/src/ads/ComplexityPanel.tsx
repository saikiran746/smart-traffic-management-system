export default function ComplexityPanel({ complexity }: { complexity: { time: string; space: string; explanation?: string } }) {
  return (
    <div className="card stack" style={{ gap: 8 }}>
      <h3 className="card-title">Complexity</h3>
      <div className="row">
        <span className="badge badge-cyan">Time {complexity.time}</span>
        <span className="badge badge-violet">Space {complexity.space}</span>
      </div>
      <p className="small muted" style={{ margin: 0 }}>{complexity.explanation ?? 'See algorithm notes above.'}</p>
    </div>
  );
}
