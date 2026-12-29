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
  gear: number
  hydraulic_valve_permille: number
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
  ecu: string
  period_ms: number
  priority: number
  run_count: number
  state: string
  model: string
}

export interface FrameSnapshot {
  id: string
  format?: string
  payload_hex: string
  quality: string
  rpm: number
  coolant_temperature_c: number
  sequence: number
  state: string
  summary: string
}

export interface AdditionalEcuSnapshot {
  state: string
  task_model: string
  sequence: number
  control_steps: number
  gear?: number
  fault?: string
  valve_permille?: number
  engine_state?: string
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
  transmission_ecu: AdditionalEcuSnapshot
  hydraulic_ecu: AdditionalEcuSnapshot
  vehicle_control_unit: AdditionalEcuSnapshot
  firmware: {
    engine_target: string
    qemu_cortex_m: string
    qemu_reason: string
  }
  protocols: {
    educational_can: string
    j1939_subset: string
    uds: string
    isobus: string
    socketcan: {
      available: boolean
      interface: string
      reason: string
    }
  }
  diagnostics: {
    session: number
    summary: string
    isobus_claimed: boolean
  }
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
  realtime: {
    capability: {
      clock_monotonic: boolean
      affinity: boolean
      sched_fifo: boolean
      sched_rr: boolean
      preempt_rt: boolean
      cpu_count: number
      rtprio_limit: number
      fifo_reason: string
      rr_reason: string
      affinity_reason: string
      preempt_rt_reason: string
      kernel: string
    }
    model: {
      provenance: string
      clock_domain: string
      deadline_misses: number
      notes: string
      events: { simulation_time_ns: string; task: string; state: string; priority: number }[]
    }
    normal: RealtimeNativeReport
    affinity: RealtimeNativeReport
    fifo: RealtimeNativeReport
    rr: RealtimeNativeReport
    modeled_inversion: RealtimeInversionReport
    native_inversion: RealtimeInversionReport
  }
  freertos_host_traces: {
    name: string
    duration_ns: number
    period_ms: number
    host_period_overrun: boolean
    provenance: string
    clock_domain: string
  }[]
}

export interface RealtimeNativeReport {
  ran: boolean
  skipped: boolean
  skip_reason: string
  policy: string
  provenance: string
  clock_domain: string
  affinity_pinned: boolean
  cpu: number
  period_us: number
  cycles: number
  min_latency_ns: number
  avg_latency_ns: number
  max_latency_ns: number
  jitter_ns: number
  max_execution_ns: number
  deadline_misses: number
  wcet_claimed: boolean
  notes: string
}

export interface RealtimeInversionReport {
  ran: boolean
  skipped: boolean
  skip_reason: string
  provenance: string
  clock_domain: string
  high_wait_without_inherit_ns: number
  high_wait_with_inherit_ns: number
  inheritance_reduced_wait: boolean
  notes: string
}

export interface TelemetryRecord {
  signal: string
  value: number
  unit: string
  simulation_time_ns: string
  quality: string
  provenance: string
}
