export type ViewId =
  | 'tractor'
  | 'ecu'
  | 'scheduler'
  | 'can'
  | 'storage'
  | 'topology'
  | 'faults'

export interface PlantSnapshot {
  engine_rpm: number
  coolant_temperature_c: number
  engine_load_percent: number
  vehicle_speed_kph: number
  fuel_level_percent: number
  battery_voltage_v: number
  hydraulic_pressure_bar: number
  engine_running: boolean
  cooling_loss: boolean
}

export interface EngineEcuSnapshot {
  state: string
  fault: string
  fault_latched: boolean
  sequence: number
  control_steps: number
  task_model: string
}

export interface TaskSnapshot {
  name: string
  period_ms: number
  model: string
}

export interface FrameSnapshot {
  id: string
  payload_hex: string
  quality: string
  rpm: number
  coolant_temperature_c: number
  sequence: number
  state: string
}

export interface LabSnapshot {
  schema_version: number
  provenance: string
  run_id: string
  run_state: string
  node_state: string
  simulation_time_ns: string
  plant: PlantSnapshot
  engine_ecu: EngineEcuSnapshot
  tasks: TaskSnapshot[]
  storage: {
    available: boolean
    backend: string
    queued: number
    dropped: number
  }
  ingest: {
    accepted: number
    rejected: number
    dropped: number
    queue_depth: number
  }
  frames: FrameSnapshot[]
}

export interface TelemetryRecord {
  signal: string
  value: number
  unit: string
  simulation_time_ns: string
  quality: string
  provenance: string
}
