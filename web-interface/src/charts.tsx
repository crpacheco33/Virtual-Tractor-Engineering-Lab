interface Series {
  values: number[]
  color: string
  min?: number
  max?: number
}

function scale(value: number, min: number, max: number): number {
  const span = max - min || 1
  return 100 - ((value - min) / span) * 100
}

export function Sparkline({ values, color }: { values: number[]; color: string }) {
  if (values.length < 2) {
    return <div className="empty-chart">Waiting for backend records</div>
  }
  const min = Math.min(...values)
  const max = Math.max(...values)
  const points = values
    .map((value, index) => {
      const x = (index / (values.length - 1)) * 100
      return `${x},${scale(value, min, max)}`
    })
    .join(' ')
  return (
    <svg viewBox="0 0 100 100" className="sparkline" preserveAspectRatio="none">
      <polyline fill="none" stroke={color} strokeWidth="2" points={points} />
    </svg>
  )
}

export function DualAxisChart({
  left,
  right,
  leftLabel,
  rightLabel,
  times,
}: {
  left: Series
  right: Series
  leftLabel: string
  rightLabel: string
  times: number[]
}) {
  if (left.values.length < 2 || right.values.length < 2) {
    return <div className="empty-chart">Waiting for backend records</div>
  }

  const leftMin = left.min ?? Math.min(...left.values)
  const leftMax = left.max ?? Math.max(...left.values)
  const rightMin = right.min ?? Math.min(...right.values)
  const rightMax = right.max ?? Math.max(...right.values)
  const leftPoints = left.values
    .map((value, index) => `${(index / (left.values.length - 1)) * 100},${scale(value, leftMin, leftMax)}`)
    .join(' ')
  const rightPoints = right.values
    .map((value, index) => `${(index / (right.values.length - 1)) * 100},${scale(value, rightMin, rightMax)}`)
    .join(' ')
  const start = times[0] ?? 0
  const end = times[times.length - 1] ?? start

  return (
    <div className="dual-chart">
      <div className="chart-legend">
        <span style={{ color: left.color }}>{leftLabel}</span>
        <span style={{ color: right.color }}>{rightLabel}</span>
      </div>
      <div className="chart-frame">
        <div className="axis left-axis">
          <span>{leftMax.toFixed(0)}</span>
          <span>{((leftMin + leftMax) / 2).toFixed(0)}</span>
          <span>{leftMin.toFixed(0)}</span>
        </div>
        <svg viewBox="0 0 100 100" className="plot" preserveAspectRatio="none">
          <polyline fill="none" stroke={left.color} strokeWidth="1.6" points={leftPoints} />
          <polyline fill="none" stroke={right.color} strokeWidth="1.6" points={rightPoints} />
        </svg>
        <div className="axis right-axis">
          <span>{rightMax.toFixed(0)}</span>
          <span>{((rightMin + rightMax) / 2).toFixed(0)}</span>
          <span>{rightMin.toFixed(0)}</span>
        </div>
      </div>
      <div className="chart-time">
        <span>{start.toFixed(1)} s</span>
        <span>{end.toFixed(1)} s</span>
      </div>
    </div>
  )
}

export function HistogramChart({ bins }: { bins: { lower_ns: number; upper_ns: number; count: number }[] }) {
  if (bins.length === 0) {
    return <div className="empty-chart">Waiting for backend records</div>
  }
  const max = Math.max(...bins.map((bin) => bin.count), 1)
  return (
    <svg viewBox="0 0 100 40" className="sparkline" preserveAspectRatio="none">
      {bins.map((bin, index) => {
        const height = (bin.count / max) * 36
        const width = 100 / bins.length
        return (
          <rect
            key={`${bin.lower_ns}-${index}`}
            x={index * width + 1}
            y={38 - height}
            width={Math.max(1, width - 2)}
            height={height}
            fill="#7cff6b"
          />
        )
      })}
    </svg>
  )
}

export function TrendChart({
  primary,
  secondary,
  primaryLabel,
  secondaryLabel,
  times,
}: {
  primary: number[]
  secondary: number[]
  primaryLabel: string
  secondaryLabel: string
  times: number[]
}) {
  return (
    <DualAxisChart
      left={{ values: primary, color: '#4cc9f0' }}
      right={{ values: secondary, color: '#f0b429' }}
      leftLabel={primaryLabel}
      rightLabel={secondaryLabel}
      times={times}
    />
  )
}
