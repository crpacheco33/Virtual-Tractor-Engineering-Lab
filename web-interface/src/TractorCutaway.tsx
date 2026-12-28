interface TractorCutawayProps {
  engineState: string
  coolingLoss: boolean
}

export function TractorCutaway({ engineState, coolingLoss }: TractorCutawayProps) {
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
    </div>
  )
}
