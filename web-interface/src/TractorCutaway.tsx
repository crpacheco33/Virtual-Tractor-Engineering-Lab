interface TractorCutawayProps {
  engineState: string
  coolingLoss: boolean
  onHotspot?: (id: string) => void
}

const HOTSPOTS: { id: string; label: string; left: string; top: string }[] = [
  { id: 'engine', label: 'Engine ECU', left: '26.2%', top: '67.8%' },
  { id: 'steering', label: 'Steering ECU', left: '52.8%', top: '44.4%' },
  { id: 'vcu', label: 'VCU', left: '70.1%', top: '46.8%' },
  { id: 'hydraulic', label: 'Hydraulic ECU', left: '76.8%', top: '65.8%' },
  { id: 'transmission', label: 'Transmission ECU', left: '58.6%', top: '81.8%' },
]

export function TractorCutaway({ engineState, coolingLoss, onHotspot }: TractorCutawayProps) {
  const tone =
    engineState === 'FAULT' ? 'fault' : engineState === 'WARNING' || coolingLoss ? 'warning' : 'ok'

  return (
    <div className={`tractor-stage ${tone}`}>
      <img
        className="tractor-photo"
        src="/tractor-cutaway.png"
        alt="Educational tractor cutaway with labeled ECUs"
      />
      <div className="engine-beacon" aria-hidden="true" />
      {HOTSPOTS.map((hotspot) => (
        <button
          key={hotspot.id}
          type="button"
          className="ecu-hotspot"
          style={{ left: hotspot.left, top: hotspot.top }}
          aria-label={hotspot.label}
          onClick={() => onHotspot?.(hotspot.id)}
        />
      ))}
    </div>
  )
}
