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
  distribution?: {
    active: boolean
    mode: string
    supervisor_drops: number
    nodes: {
      id: string
      state: string
      heartbeat_age_ms: number
      restart_count: number
      config_revision: number
      accepted: number
      dropped: number
      queued: number
      pid: number
    }[]
    capability: {
      sqlite_backend: string
      spdk_available: boolean
      spdk_status: string
      spdk_reason: string
      qemu_available: boolean
      qemu_status: string
      qemu_reason: string
      hugepages_available: boolean
      hugepage_reason: string
      system_nvme_present: boolean
      nvme_policy: string
    }
    benchmark: {
      backend?: string
      ran?: boolean
      records_written?: number
      records_queried?: number
      elapsed_ns?: number
      durability?: string
      spdk_compared?: boolean
      notes?: string
    }
  }
  frames: FrameSnapshot[]
  realtime: {
    status: {
      state: string
      progress_percent: number
      detail: string
      busy: boolean
    }
    environment: {
      kernel: string
      cpu_count: number
      loadavg: string
      notes: string
    }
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
      loadavg: string
      probe_mode: string
    }
    model: RealtimeModelReport
    overload_model: RealtimeModelReport
    normal: RealtimeNativeReport
    affinity: RealtimeNativeReport
    fifo: RealtimeNativeReport
    rr: RealtimeNativeReport
    modeled_inversion: RealtimeInversionReport
    native_inversion: RealtimeInversionReport
    freertos_experiment: {
      ran: boolean
      skipped: boolean
      skip_reason: string
      provenance: string
      clock_domain: string
      deadline_overruns: number
      notes: string
      events: RealtimeEvent[]
    }
    comparison_notes: string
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

export interface RealtimeEvent {
  simulation_time_ns: string
  task: string
  state: string
  priority: number
  effective_priority: number
  mutex_owner: string
  job_id: number
}

export interface RealtimeModelReport {
  provenance: string
  clock_domain: string
  scenario: string
  deadline_misses: number
  notes: string
  tasks: { name: string; id: number; priority: number; period_ms: number; deadline_ms: number; execution_ms: number }[]
  events: RealtimeEvent[]
}

export interface RealtimeNativeReport {
  ran: boolean
  skipped: boolean
  skip_reason: string
  policy: string
  provenance: string
  clock_domain: string
  affinity_pinned: boolean
  affinity_verified: boolean
  cpu: number
  period_us: number
  cycles: number
  min_latency_ns: number
  avg_latency_ns: number
  median_latency_ns: number
  p95_latency_ns: number
  p99_latency_ns: number
  p999_latency_ns: number
  max_latency_ns: number
  jitter_ns: number
  jitter_range_ns: number
  max_execution_ns: number
  deadline_misses: number
  cpu_utilization: number
  wcet_claimed: boolean
  notes: string
  latency_histogram: { lower_ns: number; upper_ns: number; count: number }[]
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
  without_inherit_events: RealtimeEvent[]
  with_inherit_events: RealtimeEvent[]
}

export interface TelemetryRecord {
  signal: string
  value: number
  unit: string
  simulation_time_ns: string
  quality: string
  provenance: string
}
