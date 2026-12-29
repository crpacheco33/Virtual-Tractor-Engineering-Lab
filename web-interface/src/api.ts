import type { LabSnapshot, TelemetryRecord } from './types'

async function request<T>(path: string, init?: RequestInit): Promise<T> {
  const response = await fetch(path, {
    headers: { 'Content-Type': 'application/json' },
    ...init,
  })
  if (!response.ok) {
    throw new Error(`${path} failed with ${response.status}`)
  }
  return (await response.json()) as T
}

export function fetchSnapshot(): Promise<LabSnapshot> {
  return request<LabSnapshot>('/snapshot')
}

export function post(path: string, body: Record<string, unknown> = {}): Promise<unknown> {
  return request(path, { method: 'POST', body: JSON.stringify(body) })
}

export function fetchTelemetry(runId: string, limit = 500): Promise<TelemetryRecord[]> {
  if (!runId) {
    return Promise.resolve([])
  }
  return request<TelemetryRecord[]>(
    `/runs/${runId}/telemetry?from=0&to=18446744073709551615&limit=${limit}`,
  )
}
