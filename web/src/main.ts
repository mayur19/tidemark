// Equipment tree on the left, trend chart on the right. The chart asks the
// server for a pixel-aware answer at the canvas width and draws a min/max
// band per pixel with the first/last line through it.

type Quality = "good" | "uncertain" | "bad";
type Pt = [number, number, Quality];

interface SensorInfo {
  id: number;
  tag: string;
  kind: string;
  uom: string;
  lo: number;
  hi: number;
  startNs: number;
  archive: boolean;
}
interface UnitInfo { name: string; sensors: SensorInfo[] }
interface SiteInfo { name: string; kind: string; units: UnitInfo[] }
interface TreeInfo { profile: string; sites: SiteInfo[] }

interface BucketInfo { t0: number; t1: number; count: number; bad: number; first?: Pt; last?: Pt; min?: Pt; max?: Pt }
interface TrendInfo { buckets: BucketInfo[]; prev?: Pt; next?: Pt }

const LIVE_START_NS = 1767225600000000000n;
const statusEl = document.getElementById("status")!;
const treeEl = document.getElementById("tree")!;
const titleEl = document.getElementById("title")!;
const noteEl = document.getElementById("note")!;
const rangeEl = document.getElementById("range") as HTMLSelectElement;
const refEl = document.getElementById("reference") as HTMLInputElement;
const canvas = document.getElementById("chart") as HTMLCanvasElement;

let current: { sensor: SensorInfo; path: string } | null = null;

async function getJSON<T>(url: string): Promise<T> {
  const res = await fetch(url);
  const body = await res.json();
  if (!res.ok) throw new Error(body?.error?.message ?? `HTTP ${res.status}`);
  return body as T;
}

function renderTree(tree: TreeInfo): void {
  treeEl.textContent = "";
  for (const site of tree.sites) {
    const sd = document.createElement("details");
    const ss = document.createElement("summary");
    ss.textContent = `${site.name} (${site.kind})`;
    sd.append(ss);
    for (const unit of site.units) {
      const ud = document.createElement("details");
      const us = document.createElement("summary");
      us.textContent = unit.name;
      ud.append(us);
      for (const s of unit.sensors) {
        const b = document.createElement("button");
        b.textContent = `${s.tag} ${s.uom}`;
        if (s.archive) {
          const h = document.createElement("span");
          h.className = "hist";
          h.textContent = "10 y";
          b.append(h);
        }
        b.addEventListener("click", () => {
          treeEl.querySelectorAll("button.active").forEach((x) => x.classList.remove("active"));
          b.classList.add("active");
          current = { sensor: s, path: `${site.name} / ${unit.name} / ${s.tag}` };
          void draw();
        });
        ud.append(b);
      }
      sd.append(ud);
    }
    treeEl.append(sd);
  }
}

function windowFor(s: SensorInfo): { t0: bigint; t1: bigint } {
  const span = BigInt(rangeEl.value) * 1_000_000_000n;
  // Archive sensors end where live data starts; live-only sensors start there.
  if (s.archive) return { t0: LIVE_START_NS - span, t1: LIVE_START_NS };
  return { t0: LIVE_START_NS, t1: LIVE_START_NS + span };
}

async function draw(): Promise<void> {
  if (!current) return;
  const { sensor, path } = current;
  titleEl.textContent = path;
  const width = Math.max(100, Math.floor(canvas.clientWidth));
  const { t0, t1 } = windowFor(sensor);
  const endpoint = refEl.checked ? "/api/reference-trend" : "/api/trend";
  const started = performance.now();
  noteEl.textContent = "loading…";
  try {
    const r = await getJSON<TrendInfo>(`${endpoint}?sensor=${sensor.id}&t0=${t0}&t1=${t1}&width=${width}`);
    paint(r, sensor, width);
    const n = r.buckets.reduce((a, b) => a + b.count, 0);
    noteEl.textContent = `${n.toLocaleString()} readings in ${width} buckets, ${Math.round(performance.now() - started)} ms`;
  } catch (e) {
    paint({ buckets: [] }, sensor, width);
    noteEl.textContent = String((e as Error).message);
  }
}

function paint(r: TrendInfo, s: SensorInfo, width: number): void {
  const dpr = window.devicePixelRatio || 1;
  const height = Math.max(200, canvas.clientHeight);
  canvas.width = width * dpr;
  canvas.height = height * dpr;
  const ctx = canvas.getContext("2d")!;
  ctx.scale(dpr, dpr);
  ctx.clearRect(0, 0, width, height);
  let lo = Infinity, hi = -Infinity;
  for (const b of r.buckets) {
    if (b.min) lo = Math.min(lo, b.min[1]);
    if (b.max) hi = Math.max(hi, b.max[1]);
  }
  if (!isFinite(lo)) { lo = s.lo; hi = s.hi; }
  if (hi === lo) { hi += 1; lo -= 1; }
  const pad = 12;
  const y = (v: number) => pad + (height - 2 * pad) * (1 - (v - lo) / (hi - lo));
  ctx.fillStyle = "#c9dcec";
  ctx.strokeStyle = "#1f5f8b";
  ctx.lineWidth = 1;
  ctx.beginPath();
  let drawing = false;
  r.buckets.forEach((b, x) => {
    if (!b.min || !b.max || !b.first || !b.last) { drawing = false; return; }
    ctx.fillRect(x, y(b.max[1]), 1, Math.max(1, y(b.min[1]) - y(b.max[1])));
    if (!drawing) { ctx.moveTo(x + 0.5, y(b.first[1])); drawing = true; }
    else ctx.lineTo(x + 0.5, y(b.first[1]));
    ctx.lineTo(x + 0.5, y(b.last[1]));
  });
  ctx.stroke();
  ctx.fillStyle = "#5a6878";
  ctx.font = "11px system-ui";
  ctx.fillText(`${hi.toPrecision(5)} ${s.uom}`, 4, 11);
  ctx.fillText(`${lo.toPrecision(5)} ${s.uom}`, 4, height - 3);
  const bad = r.buckets.reduce((a, b) => a + b.bad, 0);
  if (bad > 0) ctx.fillText(`${bad} bad-quality readings hidden`, width - 190, 11);
}

rangeEl.addEventListener("change", () => void draw());
refEl.addEventListener("change", () => void draw());
window.addEventListener("resize", () => void draw());

getJSON<TreeInfo>("/api/tree")
  .then((t) => {
    renderTree(t);
    const n = t.sites.reduce((a, s) => a + s.units.reduce((b, u) => b + u.sensors.length, 0), 0);
    statusEl.textContent = `profile ${t.profile}: ${t.sites.length} sites, ${n} sensors`;
  })
  .catch((e) => { statusEl.textContent = `tree failed: ${(e as Error).message}`; });
