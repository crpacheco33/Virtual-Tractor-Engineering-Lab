import { useEffect, useMemo, useState, type ReactNode } from 'react'
import { fetchSnapshot, fetchTelemetry, post } from './api'
import { DualAxisChart, HistogramChart, Sparkline, TrendChart } from './charts'
import { TractorCutaway } from './TractorCutaway'
import type { LabSnapshot, RealtimeEvent, TelemetryRecord, ViewId } from './types'
import './App.css'

const NAV: { id: ViewId; label: string; icon: ReactNode }[] = [
  { id: 'tractor', label: 'Tractor', icon: <NavIcon kind="tractor" /> },
  { id: 'ecu', label: 'ECU Inspector', icon: <NavIcon kind="ecu" /> },
  { id: 'scheduler', label: 'Task Timeline', icon: <NavIcon kind="clock" /> },
  { id: 'can', label: 'CAN Analyzer', icon: <NavIcon kind="can" /> },
  { id: 'storage', label: 'Storage', icon: <NavIcon kind="storage" /> },
  { id: 'topology', label: 'System Topology', icon: <NavIcon kind="topology" /> },
  { id: 'faults', label: 'Fault Injection', icon: <NavIcon kind="fault" /> },
]

function NavIcon({ kind }: { kind: string }) {
  const common = { width: 16, height: 16, viewBox: '0 0 16 16', fill: 'none', stroke: 'currentColor', strokeWidth: 1.4 }
  if (kind === 'tractor') {
    return (
      <svg {...common}>
        <circle cx="4.5" cy="11.5" r="2" />
        <circle cx="12" cy="12" r="1.5" />
        <path d="M2 10.5h2.2L6 6.5h4.2L13 9.2H14v2.2" />
      </svg>
    )
  }
  if (kind === 'ecu') {
    return (
      <svg {...common}>
        <rect x="3" y="3" width="10" height="10" rx="1.5" />
        <path d="M1.5 6h1.5M1.5 10h1.5M13 6h1.5M13 10h1.5M6 1.5v1.5M10 1.5v1.5M6 13v1.5M10 13v1.5" />
      </svg>
    )
  }
  if (kind === 'clock') {
    return (
      <svg {...common}>
        <circle cx="8" cy="8" r="5.5" />
        <path d="M8 5v3.2L10.4 10" />
      </svg>
    )
  }
  if (kind === 'can') {
    return (
      <svg {...common}>
        <rect x="2" y="5" width="12" height="6" rx="1.2" />
        <path d="M4.5 8h7" />
      </svg>
    )
  }
  if (kind === 'storage') {
    return (
      <svg {...common}>
        <ellipse cx="8" cy="4.2" rx="5" ry="1.8" />
        <path d="M3 4.2v7.2c0 1 2.2 1.8 5 1.8s5-.8 5-1.8V4.2" />
      </svg>
    )
  }
  if (kind === 'topology') {
    return (
      <svg {...common}>
        <circle cx="3.5" cy="8" r="1.6" />
        <circle cx="12.5" cy="4.5" r="1.6" />
        <circle cx="12.5" cy="11.5" r="1.6" />
        <path d="M5 8h3.2L11 5.2M8.2 8 11 10.8" />
      </svg>
    )
  }
  return (
    <svg {...common}>
      <path d="M8 2.4 14 13.2H2L8 2.4Z" />
      <path d="M8 6.4v3.2M8 11.2v.6" />
    </svg>
  )
}

function formatTime(ns: string): string {
  const seconds = Number(ns) / 1_000_000_000
  return Number.isFinite(seconds) ? `${seconds.toFixed(2)} s` : '—'
}

function simSeconds(ns: string): number {
  const seconds = Number(ns) / 1_000_000_000
  return Number.isFinite(seconds) ? seconds : 0
}

function taskState(task: { name: string; state?: string }, snapshot: LabSnapshot | null): string {
  if (!snapshot || snapshot.run_state === 'idle' || snapshot.run_state === 'stopped') {
    return 'Idle'
  }
  if (snapshot.run_state === 'paused') {
    return 'Paused'
  }
  if (task.state) {
    return task.state
  }
  return snapshot.run_state === 'running' ? 'Ready' : 'Idle'
}

function taskOrder(name: string): number {
  if (name === 'Engine Control') {
    return 1
  }
  if (name === 'Sensor Read') {
    return 2
  }
  if (name === 'CAN Tx') {
    return 3
  }
  if (name === 'Diagnostics') {
    return 4
  }
  if (name === 'Transmission Control') {
    return 5
  }
  if (name === 'Hydraulic Control') {
    return 6
  }
  return 7
}

function GanttChart({ events, tasks }: { events: RealtimeEvent[]; tasks: string[] }) {
  if (events.length === 0 || tasks.length === 0) {
    return <div className="empty-chart">Waiting for backend records</div>
  }
  const end = Math.max(...events.map((event) => Number(event.simulation_time_ns)), 1)
  return (
    <div className="gantt">
      {tasks.map((task) => {
        const bars: { start: number; end: number }[] = []
        let start: number | null = null
        for (const event of events) {
          if (event.task !== task) {
            continue
          }
          const time = Number(event.simulation_time_ns)
          if (event.state === 'Running') {
            start = time
          }
          if (start !== null && (event.state === 'Preempted' || event.state === 'Complete' || event.state === 'Blocked')) {
            bars.push({ start, end: time === start ? time + 1_000_000 : time })
            start = null
          }
        }
        return (
          <div key={task} className="gantt-row">
            <span>{task}</span>
            <div className="gantt-track">
              {bars.map((bar, index) => (
                <i
                  key={`${task}-${index}`}
                  style={{ left: `${(bar.start / end) * 100}%`, width: `${Math.max(1, ((bar.end - bar.start) / end) * 100)}%` }}
                />
              ))}
            </div>
          </div>
        )
      })}
    </div>
  )
}

function TableScroll({ children }: { children: ReactNode }) {
  return <div className="table-scroll">{children}</div>
}

function InversionTable({ title, events }: { title: string; events: RealtimeEvent[] }) {
  return (
    <div>
      <h4>{title}</h4>
      <TableScroll>
        <table>
          <thead>
            <tr>
              <th>Time</th>
              <th>Task</th>
              <th>State</th>
              <th>Owner</th>
              <th>Effective</th>
            </tr>
          </thead>
          <tbody>
            {events.slice(0, 24).map((event, index) => (
              <tr key={`${title}-${index}`}>
                <td>{formatTime(event.simulation_time_ns)}</td>
                <td>{event.task}</td>
                <td>{event.state}</td>
                <td>{event.mutex_owner || '—'}</td>
                <td>{event.effective_priority}</td>
              </tr>
            ))}
          </tbody>
        </table>
      </TableScroll>
    </div>
  )
}

function scheduleBlocks(periodMs: number, color: string) {
  const blocks = []
  for (let t = 0; t < 100; t += periodMs) {
    blocks.push(
      <span
        key={`${periodMs}-${t}`}
        className="schedule-block"
        style={{ left: `${t}%`, width: `${Math.min(periodMs, 100 - t) * 0.35}%`, background: color }}
      />,
    )
  }
  return blocks
}

export default function App() {
  const [view, setView] = useState<ViewId>('tractor')
  const [snapshot, setSnapshot] = useState<LabSnapshot | null>(null)
  const [history, setHistory] = useState<LabSnapshot[]>([])
  const [records, setRecords] = useState<TelemetryRecord[]>([])
  const [error, setError] = useState<string | null>(null)
  const [actionError, setActionError] = useState<string | null>(null)
  const [throttle, setThrottle] = useState(40)
  const [load, setLoad] = useState(20)
  const [clock, setClock] = useState(() => new Date())
  const [scenario, setScenario] = useState('feasible')
  const [samples, setSamples] = useState(20)
  const [periodUs, setPeriodUs] = useState(10000)
  const [navOpen, setNavOpen] = useState(false)

  useEffect(() => {
    const timer = window.setInterval(() => setClock(new Date()), 1000)
    return () => window.clearInterval(timer)
  }, [])

  useEffect(() => {
    if (!navOpen) {
      return
    }
    const onKey = (event: KeyboardEvent) => {
      if (event.key === 'Escape') {
        setNavOpen(false)
      }
    }
    const onResize = () => {
      if (window.innerWidth > 900) {
        setNavOpen(false)
      }
    }
    window.addEventListener('keydown', onKey)
    window.addEventListener('resize', onResize)
    return () => {
      window.removeEventListener('keydown', onKey)
      window.removeEventListener('resize', onResize)
    }
  }, [navOpen])

  useEffect(() => {
    let cancelled = false
    const poll = async () => {
      try {
        const next = await fetchSnapshot()
        if (cancelled) {
          return
        }
        setSnapshot(next)
        setHistory((current) => [...current.slice(-119), next])
        setError(null)
        if (!next.run_id && !cancelled) {
          setRecords([])
        }
      } catch (caught) {
        if (!cancelled) {
          setError(caught instanceof Error ? caught.message : 'API unavailable')
        }
      }
    }
    void poll()
    const timer = window.setInterval(() => void poll(), 250)
    return () => {
      cancelled = true
      window.clearInterval(timer)
    }
  }, [])

  useEffect(() => {
    let cancelled = false
    const pollRecords = async () => {
      if (!snapshot?.run_id || view !== 'storage') {
        return
      }
      try {
        const rows = await fetchTelemetry(snapshot.run_id, 500)
        if (!cancelled) {
          setRecords(rows)
        }
      } catch (caught) {
        if (!cancelled) {
          setError(caught instanceof Error ? caught.message : 'API unavailable')
        }
      }
    }
    void pollRecords()
    const timer = window.setInterval(() => void pollRecords(), 5000)
    return () => {
      cancelled = true
      window.clearInterval(timer)
    }
  }, [snapshot?.run_id, view])

  const times = useMemo(() => history.map((item) => simSeconds(item.simulation_time_ns)), [history])
  const rpmSeries = useMemo(() => history.map((item) => item.plant.engine_rpm), [history])
  const tempSeries = useMemo(() => history.map((item) => item.plant.coolant_temperature_c), [history])
  const ingestSeries = useMemo(() => history.map((item) => item.ingest.accepted), [history])
  const dropSeries = useMemo(
    () => history.map((item) => item.ingest.dropped + item.storage.dropped),
    [history],
  )
  const historicTemp = useMemo(
    () => records.filter((row) => row.signal === 'engine.coolant_temperature').map((row) => row.value),
    [records],
  )

  const stale = snapshot === null || error !== null
  const statusLabel = error ? 'API offline' : snapshot?.run_state ?? 'idle'
  const hydraulic = snapshot ? snapshot.plant.hydraulic_pressure_bar : 0

  async function command(path: string, body: Record<string, unknown> = {}) {
    try {
      await post(path, body)
      setActionError(null)
    } catch (caught) {
      setActionError(caught instanceof Error ? caught.message : 'Command failed')
    }
  }

  async function startLab() {
    try {
      if (!snapshot?.run_id || snapshot.run_state === 'idle' || snapshot.run_state === 'stopped') {
        await post('/runs/start', { request_id: 'ui-start', seed: 1 })
      } else if (snapshot.run_state === 'paused') {
        await post('/runs/resume', { request_id: 'ui-resume' })
      }
      await post('/engine/load', { percent: load })
      await post('/engine/throttle', { percent: throttle })
      await post('/engine/start')
      setActionError(null)
    } catch (caught) {
      setActionError(caught instanceof Error ? caught.message : 'Start failed')
    }
  }

  return (
    <div className={navOpen ? 'shell nav-open' : 'shell'}>
      <header className="topbar">
        <button
          type="button"
          className="nav-toggle"
          aria-expanded={navOpen}
          aria-controls="app-nav"
          onClick={() => setNavOpen((open) => !open)}
        >
          <span className="nav-toggle-bars" aria-hidden="true" />
          <span className="sr-only">{navOpen ? 'Close navigation' : 'Open navigation'}</span>
        </button>
        <div className="brand">
          <span className="brand-mark" />
          <span className="brand-text">Virtual Tractor Engineering Lab</span>
        </div>
        <div className="stack">
          <span>Embedded</span>
          <span>FreeRTOS POSIX host</span>
          <span>Educational CAN / J1939 subset</span>
          <span>Telemetry</span>
          <span>SQLite storage</span>
        </div>
        <div className={`online ${error ? 'bad' : ''}`}>
          <span />
          {error ? 'System: Offline' : 'System: Online'}
        </div>
        <div className="clock">{clock.toLocaleString()}</div>
      </header>

      {navOpen && (
        <button
          type="button"
          className="nav-backdrop"
          aria-label="Close navigation"
          onClick={() => setNavOpen(false)}
        />
      )}

      <aside id="app-nav" className="sidebar">
        {NAV.map((item) => (
          <button
            key={item.id}
            className={view === item.id ? 'nav active' : 'nav'}
            onClick={() => {
              setView(item.id)
              setNavOpen(false)
            }}
          >
            {item.icon}
            {item.label}
          </button>
        ))}
      </aside>

      <main className="workspace">
        {view === 'tractor' && (
          <section className="dashboard">
            <div className="stage">
              <div className="stage-card">
                <strong>Tractor (Virtual)</strong>
                <div>
                  Mode:{' '}
                  {snapshot?.run_state === 'running'
                    ? snapshot.plant.engine_running
                      ? 'Operational'
                      : 'Stationary'
                    : snapshot?.run_state ?? 'idle'}
                </div>
                <div>Engine: {stale ? 'stale' : snapshot?.plant.engine_running ? 'Running' : 'Stopped'}</div>
                <div>RPM: {stale ? '—' : snapshot ? `${snapshot.plant.engine_rpm.toFixed(0)} RPM` : '—'}</div>
                <div>Hydraulic: {stale ? '—' : `${hydraulic.toFixed(1)} bar`}</div>
                <div>Gear: {stale ? '—' : snapshot?.plant.gear ?? '—'}</div>
                <div>CAN bus: educational 0x100–0x400 plus J1939, UDS, and ISOBUS learning frames</div>
                <div>Data logging: {snapshot?.storage.available ? 'Active' : 'Unavailable'}</div>
                <div>Provenance: {snapshot?.provenance ?? 'unknown'}</div>
              </div>
              <TractorCutaway
                engineState={snapshot?.engine_ecu.state ?? 'INITIALIZING'}
                coolingLoss={snapshot?.plant.cooling_loss ?? false}
                onHotspot={() => setView('ecu')}
              />
            </div>

            <div className="inspector-stack">
              <div className="card">
                <div className="card-head">
                  <h2>ECU Inspector — Engine ECU</h2>
                  <span className={`pill ${snapshot?.engine_ecu.state === 'FAULT' ? 'bad' : ''}`}>
                    {stale ? 'STALE' : snapshot?.engine_ecu.state ?? 'NO DATA'}
                  </span>
                </div>
                <p className="note">Engine ECU tasks run on the FreeRTOS POSIX host target and are released by the laboratory tick. Transmission, Hydraulic, and VCU remain cooperative simulation nodes.</p>
                <TableScroll>
                  <table>
                    <thead>
                      <tr>
                        <th>Task</th>
                        <th>Order</th>
                        <th>State</th>
                        <th>Period</th>
                      </tr>
                    </thead>
                    <tbody>
                      {(snapshot?.tasks ?? []).map((task) => (
                        <tr key={task.name}>
                          <td>{task.name}</td>
                          <td>{taskOrder(task.name)}</td>
                          <td>
                            <span className={`dot ${taskState(task, snapshot) === 'Running' ? 'on' : ''}`} />
                            {taskState(task, snapshot)}
                          </td>
                          <td>{task.period_ms} ms</td>
                        </tr>
                      ))}
                    </tbody>
                  </table>
                </TableScroll>
              </div>

              <div className="card">
                <div className="card-head">
                  <h3>Educational timeline (100 ms window)</h3>
                </div>
                <p className="note">Period markers from documented educational periods. FreeRTOS Engine tasks are observed separately through run counts and blocked/running state. This is not a CPU occupancy measurement.</p>
                <div className="schedule">
                  {(snapshot?.tasks ?? [])
                    .filter((task) => task.period_ms <= 100)
                    .map((task, index) => (
                      <div key={task.name} className="schedule-row">
                        <span>{task.name}</span>
                        <div className="schedule-track">{scheduleBlocks(task.period_ms, ['#7CFF6B', '#4cc9f0', '#f0b429'][index] ?? '#7CFF6B')}</div>
                      </div>
                    ))}
                  <div className="schedule-scale">
                    <span>0 ms</span>
                    <span>20</span>
                    <span>40</span>
                    <span>60</span>
                    <span>80</span>
                    <span>100 ms</span>
                  </div>
                </div>
              </div>

              <div className="card">
                <div className="card-head">
                  <h3>Sensor plot (Engine)</h3>
                </div>
                <DualAxisChart
                  left={{ values: tempSeries, color: '#4cc9f0', min: 0, max: 140 }}
                  right={{ values: rpmSeries, color: '#f0b429', min: 0, max: 3000 }}
                  leftLabel="Temperature °C"
                  rightLabel="RPM"
                  times={times}
                />
              </div>
            </div>

            <div className="controls card">
              <button onClick={() => void startLab()}>Start run</button>
              <button onClick={() => void command('/runs/pause', { request_id: 'ui-pause' })}>Pause</button>
              <button onClick={() => void command('/runs/resume', { request_id: 'ui-resume' })}>Resume</button>
              <button onClick={() => void command('/runs/step', { request_id: 'ui-step', count: 10 })}>Step</button>
              <button onClick={() => void command('/engine/stop')}>Stop engine</button>
              <button onClick={() => void command('/runs/stop', { request_id: 'ui-stop' })}>Stop run</button>
              <label>
                Throttle {throttle}%
                <input
                  type="range"
                  min="0"
                  max="100"
                  value={throttle}
                  onChange={(event) => {
                    const value = Number(event.target.value)
                    setThrottle(value)
                    void command('/engine/throttle', { percent: value })
                  }}
                />
              </label>
              <label>
                Load {load}%
                <input
                  type="range"
                  min="0"
                  max="100"
                  value={load}
                  onChange={(event) => {
                    const value = Number(event.target.value)
                    setLoad(value)
                    void command('/engine/load', { percent: value })
                  }}
                />
              </label>
              {(error || actionError) && (
                <div className="error">{error ?? actionError}. Displayed values are stale when the API is offline.</div>
              )}
            </div>

            <div className="card architecture">
              <div className="card-head">
                <h3>System Architecture & Data Flow</h3>
                <div className="scc-pill">SCC / Control Plane · {statusLabel}</div>
              </div>
              <div className="flow">
                <div className="flow-card">
                  <strong>Tractor ECUs</strong>
                  <span>Engine FreeRTOS · Transmission / Hydraulic / VCU</span>
                </div>
                <div className="flow-arrow">→</div>
                <div className="flow-card">
                  <strong>Virtual CAN</strong>
                  <span>Educational, J1939, UDS, ISOBUS</span>
                </div>
                <div className="flow-arrow">→</div>
                <div className="flow-card">
                  <strong>Linux ingest</strong>
                  <span>Accepted {snapshot?.ingest.accepted ?? 0}</span>
                </div>
                <div className="flow-arrow">→</div>
                <div className="flow-card">
                  <strong>Processing</strong>
                  <span>Decoded rpm, temperature, state</span>
                </div>
                <div className="flow-arrow">→</div>
                <div className="flow-card">
                  <strong>SQLite</strong>
                  <span>{snapshot?.storage.available ? 'Records available' : 'Degraded'}</span>
                </div>
              </div>
            </div>

            <div className="card trends">
              <div className="card-head">
                <h3>System Trends</h3>
              </div>
              <p className="note">Counters come from ingest and storage health. Scheduler latency and deadline misses are shown in Task Timeline from backend experiments.</p>
              <TrendChart
                primary={ingestSeries}
                secondary={dropSeries}
                primaryLabel="Ingest accepted"
                secondaryLabel="Dropped records"
                times={times}
              />
              <div className="kv compact">
                <div>Sim time: {snapshot ? formatTime(snapshot.simulation_time_ns) : '—'}</div>
                <div>Records: {records.length}</div>
                <div>Latest quality: {records.at(-1)?.quality ?? 'none'}</div>
              </div>
            </div>
          </section>
        )}

        {view === 'ecu' && (
          <section className="panel">
            <h2>ECU Inspector</h2>
            <p className="note">Engine values come from the FreeRTOS POSIX host target. Transmission, Hydraulic, and VCU values come from cooperative ECU snapshots. QEMU Cortex-M is skipped on this host.</p>
            <div className="kv">
              <div>Engine state: {stale ? 'stale' : snapshot?.engine_ecu.state}</div>
              <div>Engine fault: {stale ? 'stale' : snapshot?.engine_ecu.fault}</div>
              <div>Latched: {snapshot?.engine_ecu.fault_latched ? 'yes' : 'no'}</div>
              <div>Engine control steps: {snapshot?.engine_ecu.control_steps ?? '—'}</div>
              <div>Engine task model: {snapshot?.engine_ecu.task_model ?? '—'}</div>
              <div>Engine sequence: {snapshot?.engine_ecu.sequence ?? '—'}</div>
              <div>Transmission: {snapshot?.transmission_ecu.state ?? '—'} · gear {snapshot?.transmission_ecu.gear ?? '—'}</div>
              <div>Hydraulic: {snapshot?.hydraulic_ecu.state ?? '—'} · valve {snapshot?.hydraulic_ecu.valve_permille ?? '—'} permille</div>
              <div>VCU: {snapshot?.vehicle_control_unit.state ?? '—'} · engine {snapshot?.vehicle_control_unit.engine_state ?? '—'}</div>
              <div>Firmware target: {snapshot?.firmware.engine_target ?? '—'}</div>
              <div>QEMU Cortex-M: {snapshot?.firmware.qemu_cortex_m ?? '—'}</div>
            </div>
            <TableScroll>
              <table>
                <thead>
                  <tr>
                    <th>Task</th>
                    <th>Order</th>
                    <th>Period</th>
                    <th>Model</th>
                    <th>State</th>
                  </tr>
                </thead>
                <tbody>
                  {(snapshot?.tasks ?? []).map((task) => (
                    <tr key={task.name}>
                      <td>{task.name}</td>
                      <td>{taskOrder(task.name)}</td>
                      <td>{task.period_ms} ms</td>
                      <td>{task.model}</td>
                      <td>{taskState(task, snapshot)}</td>
                    </tr>
                  ))}
                </tbody>
              </table>
            </TableScroll>
          </section>
        )}

        {view === 'scheduler' && (
          <section className="panel">
            <h2>Real-time execution lab</h2>
            <p className="note">
              The scheduler model uses simulation time. Native measurements use the host monotonic clock. Observed
              maximum latency is not a proven WCET. Missing SCHED_FIFO, SCHED_RR, or PREEMPT_RT is reported as skipped.
            </p>
            <div className="badge-row">
              <span className="prov simulated">SIMULATED</span>
              <span className="prov freertos">FREERTOS HOST</span>
              <span className="prov native">NATIVE LINUX</span>
              <span className="prov skipped">SKIPPED</span>
            </div>
            <div className="controls">
              <label>
                Scenario
                <select value={scenario} onChange={(event) => setScenario(event.target.value)}>
                  <option value="feasible">feasible</option>
                  <option value="overload">overload</option>
                  <option value="equal_priority">equal_priority</option>
                </select>
              </label>
              <label>
                Samples
                <input type="number" min={4} max={40} value={samples} onChange={(event) => setSamples(Number(event.target.value))} />
              </label>
              <label>
                Period us
                <input type="number" min={1000} max={20000} value={periodUs} onChange={(event) => setPeriodUs(Number(event.target.value))} />
              </label>
              <button
                disabled={snapshot?.realtime.status.busy}
                onClick={() =>
                  void command('/realtime/run', {
                    request_id: 'ui-rt',
                    scenario,
                    samples,
                    period_us: periodUs,
                    work_ns: 150000,
                  })
                }
              >
                Run experiment
              </button>
              <button onClick={() => window.open('/realtime/export', '_blank')}>Export JSON</button>
            </div>
            <div className="kv">
              <div>
                Experiment: {snapshot?.realtime.status.state ?? 'idle'} ({snapshot?.realtime.status.progress_percent ?? 0}%)
              </div>
              <div>Kernel: {snapshot?.realtime.capability.kernel ?? '—'}</div>
              <div>Load average: {snapshot?.realtime.environment.loadavg || snapshot?.realtime.capability.loadavg || '—'}</div>
              <div>Probe: {snapshot?.realtime.capability.probe_mode ?? '—'}</div>
              <div>Affinity: {snapshot?.realtime.capability.affinity ? 'available' : snapshot?.realtime.capability.affinity_reason ?? '—'}</div>
              <div>SCHED_FIFO: {snapshot?.realtime.capability.sched_fifo ? 'available' : `skipped: ${snapshot?.realtime.capability.fifo_reason ?? '—'}`}</div>
              <div>SCHED_RR: {snapshot?.realtime.capability.sched_rr ? 'available' : `skipped: ${snapshot?.realtime.capability.rr_reason ?? '—'}`}</div>
              <div>PREEMPT_RT: {snapshot?.realtime.capability.preempt_rt ? 'available' : `skipped: ${snapshot?.realtime.capability.preempt_rt_reason ?? '—'}`}</div>
              <div>Model deadline misses: {snapshot?.realtime.model.deadline_misses ?? '—'}</div>
              <div>Overload deadline misses: {snapshot?.realtime.overload_model.deadline_misses ?? '—'}</div>
              <div>
                Native SCHED_OTHER:{' '}
                {snapshot?.realtime.normal.ran
                  ? `max ${snapshot.realtime.normal.max_latency_ns} ns, median ${snapshot.realtime.normal.median_latency_ns} ns, p95 ${snapshot.realtime.normal.p95_latency_ns} ns, jitter ${snapshot.realtime.normal.jitter_ns} ns, misses ${snapshot.realtime.normal.deadline_misses}`
                  : snapshot?.realtime.normal.skipped
                    ? `skipped: ${snapshot.realtime.normal.skip_reason}`
                    : 'not run yet'}
              </div>
              <div>
                Native affinity:{' '}
                {snapshot?.realtime.affinity.ran
                  ? `pinned cpu ${snapshot.realtime.affinity.cpu}, verified ${snapshot.realtime.affinity.affinity_verified ? 'yes' : 'no'}, max latency ${snapshot.realtime.affinity.max_latency_ns} ns`
                  : snapshot?.realtime.affinity.skipped
                    ? `skipped: ${snapshot.realtime.affinity.skip_reason}`
                    : 'not run yet'}
              </div>
              <div>
                Policy comparison: SCHED_OTHER {snapshot?.realtime.normal.ran ? `${snapshot.realtime.normal.max_latency_ns} ns` : '—'}; FIFO{' '}
                {snapshot?.realtime.fifo.skipped ? 'SKIPPED' : snapshot?.realtime.fifo.ran ? `${snapshot.realtime.fifo.max_latency_ns} ns` : 'not run'}; RR{' '}
                {snapshot?.realtime.rr.skipped ? 'SKIPPED' : snapshot?.realtime.rr.ran ? `${snapshot.realtime.rr.max_latency_ns} ns` : 'not run'}
              </div>
              <div>
                Modeled inversion wait: {snapshot?.realtime.modeled_inversion.high_wait_without_inherit_ns ?? '—'} ns without
                inheritance, {snapshot?.realtime.modeled_inversion.high_wait_with_inherit_ns ?? '—'} ns with inheritance
              </div>
              <div>
                Native inversion:{' '}
                {snapshot?.realtime.native_inversion.ran
                  ? `${snapshot.realtime.native_inversion.high_wait_without_inherit_ns} / ${snapshot.realtime.native_inversion.high_wait_with_inherit_ns} ns`
                  : `skipped: ${snapshot?.realtime.native_inversion.skip_reason ?? 'not run'}`}
              </div>
              <div>
                FreeRTOS experiment:{' '}
                {snapshot?.realtime.freertos_experiment.ran
                  ? `${snapshot.realtime.freertos_experiment.events.length} host events, overruns ${snapshot.realtime.freertos_experiment.deadline_overruns}`
                  : `skipped: ${snapshot?.realtime.freertos_experiment.skip_reason ?? 'not run'}`}
              </div>
            </div>
            <h3>SIMULATED Gantt chart</h3>
            <GanttChart events={snapshot?.realtime.model.events ?? []} tasks={(snapshot?.realtime.model.tasks ?? []).map((task) => task.name)} />
            <h3>Task state transition timeline</h3>
            <TableScroll>
              <table>
                <thead>
                  <tr>
                    <th>Sim time</th>
                    <th>Task</th>
                    <th>State</th>
                    <th>Priority</th>
                    <th>Effective</th>
                  </tr>
                </thead>
                <tbody>
                  {(snapshot?.realtime.model.events ?? []).slice(0, 80).map((event, index) => (
                    <tr key={`${event.simulation_time_ns}-${event.task}-${index}`} className={event.state === 'DeadlineMiss' ? 'miss-row' : undefined}>
                      <td>{formatTime(event.simulation_time_ns)}</td>
                      <td>{event.task}</td>
                      <td>{event.state}</td>
                      <td>{event.priority}</td>
                      <td>{event.effective_priority}</td>
                    </tr>
                  ))}
                </tbody>
              </table>
            </TableScroll>
            <h3>SIMULATED priority inversion, mutex ownership, and effective priority</h3>
            <p className="note">{snapshot?.realtime.modeled_inversion.notes ?? 'Waiting for backend simulation events.'}</p>
            <div className="split-tables">
              <InversionTable title="Without inheritance" events={snapshot?.realtime.modeled_inversion.without_inherit_events ?? []} />
              <InversionTable title="With inheritance" events={snapshot?.realtime.modeled_inversion.with_inherit_events ?? []} />
            </div>
            <h3>NATIVE LINUX latency distribution</h3>
            <HistogramChart bins={snapshot?.realtime.normal.latency_histogram ?? []} />
            <h3>NATIVE LINUX jitter</h3>
            <p className="note">
              Jitter is the sample standard deviation of wakeup latency. Range {snapshot?.realtime.normal.jitter_range_ns ?? '—'} ns.
              P99 {snapshot?.realtime.normal.p99_latency_ns ?? '—'} ns, P99.9 {snapshot?.realtime.normal.p999_latency_ns ?? '—'} ns.
              CPU utilization {snapshot?.realtime.normal.cpu_utilization ?? '—'}.
            </p>
            <Sparkline
              values={(snapshot?.realtime.normal.latency_histogram ?? []).map((bin) => bin.count)}
              color="#4cc9f0"
            />
            <h3>FreeRTOS Engine lockstep traces</h3>
            <p className="note">These durations are host-monotonic observations of the POSIX FreeRTOS port. They are not simulation time and not WCET.</p>
            <TableScroll>
              <table>
                <thead>
                  <tr>
                    <th>Task</th>
                    <th>Duration ns</th>
                    <th>Period</th>
                    <th>Host overrun</th>
                  </tr>
                </thead>
                <tbody>
                  {(snapshot?.freertos_host_traces ?? []).slice().reverse().map((trace, index) => (
                    <tr key={`${trace.name}-${index}`}>
                      <td>{trace.name}</td>
                      <td>{trace.duration_ns}</td>
                      <td>{trace.period_ms} ms</td>
                      <td>{trace.host_period_overrun ? 'yes' : 'no'}</td>
                    </tr>
                  ))}
                </tbody>
              </table>
            </TableScroll>
            <h3>FREERTOS HOST experiment events</h3>
            <p className="note">{snapshot?.realtime.freertos_experiment.notes ?? 'Independent FreeRTOS experiment events appear after a run.'}</p>
            <TableScroll>
              <table>
                <thead>
                  <tr>
                    <th>Host time</th>
                    <th>Task</th>
                    <th>State</th>
                    <th>Priority</th>
                  </tr>
                </thead>
                <tbody>
                  {(snapshot?.realtime.freertos_experiment.events ?? []).slice(0, 40).map((event, index) => (
                    <tr key={`${event.simulation_time_ns}-${event.task}-${index}`}>
                      <td>{event.simulation_time_ns}</td>
                      <td>{event.task}</td>
                      <td>{event.state}</td>
                      <td>{event.priority}</td>
                    </tr>
                  ))}
                </tbody>
              </table>
            </TableScroll>
            <div className="timeline">
              {(snapshot?.tasks ?? []).map((task) => (
                <div key={task.name} className="timeline-row">
                  <span>{task.name}</span>
                  <div className="timeline-bar" style={{ width: `${Math.max(8, 1000 / task.period_ms)}%` }} />
                  <em>{task.period_ms} ms</em>
                </div>
              ))}
            </div>
            <div>Simulation time: {snapshot ? formatTime(snapshot.simulation_time_ns) : '—'}</div>
            <div>Control steps observed: {snapshot?.engine_ecu.control_steps ?? 0}</div>
          </section>
        )}

        {view === 'can' && (
          <section className="panel">
            <h2>CAN Analyzer</h2>
            <p className="note">
              Frames come from the in-process virtual bus. Educational IDs 0x100–0x400 remain active. P5 adds an
              educational J1939 subset, single-frame UDS diagnostics, and an ISOBUS learning scenario. SocketCAN is{' '}
              {snapshot?.protocols.socketcan.available
                ? `available on ${snapshot.protocols.socketcan.interface}`
                : `skipped: ${snapshot?.protocols.socketcan.reason ?? 'capability unknown'}`}
              .
            </p>
            <div className="kv">
              <div>Diagnostic session: {snapshot?.diagnostics.session ?? '—'}</div>
              <div>Last diagnostic: {snapshot?.diagnostics.summary || 'none'}</div>
              <div>ISOBUS claimed: {snapshot?.diagnostics.isobus_claimed ? 'yes' : 'no'}</div>
            </div>
            <TableScroll>
              <table>
                <thead>
                  <tr>
                    <th>ID</th>
                    <th>Seq</th>
                    <th>State</th>
                    <th>RPM</th>
                    <th>Temp</th>
                    <th>Summary</th>
                    <th>Quality</th>
                    <th>Payload</th>
                  </tr>
                </thead>
                <tbody>
                  {(snapshot?.frames ?? [])
                    .slice()
                    .reverse()
                    .map((frame) => (
                      <tr key={`${frame.id}-${frame.sequence}-${frame.payload_hex}`}>
                        <td>{frame.id}</td>
                        <td>{frame.sequence}</td>
                        <td>{frame.state}</td>
                        <td>{frame.rpm}</td>
                        <td>{frame.coolant_temperature_c.toFixed(2)}</td>
                        <td>{frame.summary}</td>
                        <td>{frame.quality}</td>
                        <td>{frame.payload_hex}</td>
                      </tr>
                    ))}
                </tbody>
              </table>
            </TableScroll>
          </section>
        )}

        {view === 'storage' && (
          <section className="panel">
            <h2>Storage Inspector</h2>
            <p className="note">SQLite is the active backend. SPDK and QEMU NVMe stay skipped unless this host can run them on an isolated device. Query results come from the recorded run.</p>
            <div className="kv">
              <div>Backend: {snapshot?.storage.backend ?? '—'}</div>
              <div>Available: {snapshot?.storage.available ? 'yes' : 'no'}</div>
              <div>Queued: {snapshot?.storage.queued ?? 0}</div>
              <div>Dropped: {snapshot?.storage.dropped ?? 0}</div>
              <div>Historic records: {records.length}</div>
              <div>Run: {snapshot?.run_id || 'none'}</div>
              <div>Pipeline: {snapshot?.distribution?.mode ?? 'in-process'}</div>
              <div>SPDK: {snapshot?.distribution?.capability.spdk_status ?? 'skipped'} — {snapshot?.distribution?.capability.spdk_reason ?? 'probe not reported'}</div>
              <div>QEMU NVMe: {snapshot?.distribution?.capability.qemu_status ?? 'skipped'} — {snapshot?.distribution?.capability.qemu_reason ?? 'probe not reported'}</div>
              <div>NVMe policy: {snapshot?.distribution?.capability.nvme_policy ?? 'system disks are refused'}</div>
              <div>SQLite benchmark records: {snapshot?.distribution?.benchmark.records_queried ?? 'not reported'}</div>
              <div>SQLite benchmark duration ns: {snapshot?.distribution?.benchmark.elapsed_ns ?? 'not reported'}</div>
            </div>
            <h3>Historic coolant temperature</h3>
            <Sparkline values={historicTemp} color="#4cc9f0" />
          </section>
        )}

        {view === 'topology' && (
          <section className="panel">
            <h2>System Topology</h2>
            <div className="flow">
              <div className="flow-card">
                <strong>Engine ECU</strong>
                <span>FreeRTOS POSIX host</span>
              </div>
              <div className="flow-card">
                <strong>Virtual CAN</strong>
                <span>educational + J1939/UDS/ISOBUS</span>
              </div>
              <div className="flow-card">
                <strong>Ingest</strong>
                <span>{snapshot?.distribution?.nodes.find((node) => node.id === 'ingest')?.state ?? 'in-process'} · accepted {snapshot?.ingest.accepted ?? 0}</span>
              </div>
              <div className="flow-card">
                <strong>Processing</strong>
                <span>{snapshot?.distribution?.nodes.find((node) => node.id === 'processing')?.state ?? 'decoded signals'}</span>
              </div>
              <div className="flow-card">
                <strong>SQLite</strong>
                <span>{snapshot?.distribution?.nodes.find((node) => node.id === 'storage')?.state ?? (snapshot?.storage.available ? 'online' : 'degraded')}</span>
              </div>
            </div>
            <div className="kv">
              <div>SCC run: {snapshot?.run_id || 'none'}</div>
              <div>Run state: {statusLabel}</div>
              <div>Node state: {snapshot?.node_state ?? '—'}</div>
              <div>Pipeline mode: {snapshot?.distribution?.mode ?? 'in-process'}</div>
              <div>Ingest dropped: {snapshot?.ingest.dropped ?? 0}</div>
              <div>Supervisor drops: {snapshot?.distribution?.supervisor_drops ?? 0}</div>
              {(snapshot?.distribution?.nodes ?? []).map((node) => (
                <div key={node.id}>{node.id}: {node.state}, heartbeat {node.heartbeat_age_ms} ms, restarts {node.restart_count}</div>
              ))}
              <div>Provenance: {snapshot?.provenance ?? 'unknown'}</div>
            </div>
          </section>
        )}

        {view === 'faults' && (
          <section className="panel">
            <h2>Fault Injection</h2>
            <p className="note">Cooling loss changes the plant model. The Engine ECU enters WARNING or FAULT from ADC samples. FAULT stays latched until an explicit clear.</p>
            <div className="controls">
              <button onClick={() => void command('/faults/cooling-loss')}>Inject cooling loss</button>
              <button onClick={() => void command('/faults/cooling-restore')}>Restore cooling</button>
              <button onClick={() => void command('/ecu/clear-fault')}>Clear ECU fault</button>
              <button onClick={() => void command('/diagnostics/read-dtc')}>Read UDS DTCs</button>
              <button onClick={() => void command('/diagnostics/read-rpm')}>Read UDS RPM</button>
              <button onClick={() => void command('/diagnostics/clear')}>Clear UDS DTCs</button>
              <button onClick={() => void command('/runs/reset', { request_id: 'ui-reset' })}>Reset run</button>
            </div>
            <div className="kv">
              <div>Plant cooling loss: {snapshot?.plant.cooling_loss ? 'active' : 'clear'}</div>
              <div>ECU state: {snapshot?.engine_ecu.state ?? '—'}</div>
              <div>Fault: {snapshot?.engine_ecu.fault ?? '—'}</div>
              <div>Latched: {snapshot?.engine_ecu.fault_latched ? 'yes' : 'no'}</div>
              <div>Temperature: {snapshot ? `${snapshot.plant.coolant_temperature_c.toFixed(2)} degC` : '—'}</div>
              <div>UDS result: {snapshot?.diagnostics.summary || 'none'}</div>
            </div>
          </section>
        )}
      </main>
    </div>
  )
}
