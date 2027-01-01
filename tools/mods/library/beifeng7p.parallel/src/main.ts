// 北风7P - verified Online v4 release; portable protocol checks
const MAX_CAPACITY = 8
const validCapacity = (n:number) => Number.isInteger(n) && n >= 2 && n <= MAX_CAPACITY
const validId = (id:unknown) => typeof id === 'string' && /^[0-9a-f]{20}$/.test(id)
function display(row:any) {
  const digits = parseInt(row.id.slice(0, 8), 16) % 10000
  return { ...row, name: '旅人' + String(digits).padStart(4, '0') }
}
function hasFields(value:any, fields:string[]) {
  return value !== null && typeof value === 'object' && !Array.isArray(value) &&
    Object.keys(value).length === fields.length && fields.every(field => Object.prototype.hasOwnProperty.call(value, field))
}
function validChat(text:string) {
  return typeof text === 'string' && text.length > 0 && text.length <= 240 &&
    text.trim() === text && !/[\p{Cc}\p{Cf}\p{Cs}\p{Zl}\p{Zp}]/u.test(text) &&
    [...text].length <= 120 && utf8Length(text) <= 480
}
function readPose(value:any) {
  if (!hasFields(value, ['scene', 'x', 'y', 'z', 'yaw', 'actor', 'action'])) return null
  const { scene, x, y, z, yaw, actor, action } = value
  if (typeof scene !== 'string' || !/^[A-Za-z0-9_.-]{0,31}$/.test(scene) ||
      ![x, y, z].every(n => Number.isFinite(n) && Math.abs(n) < 1e6) ||
      !Number.isFinite(yaw) || Math.abs(yaw) > 100 || !Number.isInteger(actor) || actor < 0 || actor > 3 ||
      !Number.isInteger(action) || action < 0 || action > 6) return null
  return { scene, x, y, z, yaw, actor, action }
}
function readPeers(value:unknown, self:string, capacity:number) {
  if (!validCapacity(capacity) || !Array.isArray(value) || value.length < 1 || value.length >= capacity) return null
  const peers = []
  const seen = new Set([self])
  for (const item of value) {
    if (!hasFields(item, ['id', 'scene', 'x', 'y', 'z', 'yaw', 'actor', 'action'])) return null
    const { id, ...view } = item
    const pose = readPose(view)
    if (!validId(id) || seen.has(id) || !pose) return null
    seen.add(id)
    peers.push({ id, ...pose })
  }
  return peers
}
function utf8Length(text:string):number {
  let bytes=0;
  for (const ch of text) {
    const n=ch.codePointAt(0)!;
    bytes += n<128 ? 1 : n<2048 ? 2 : n<65536 ? 3 : 4;
  }
  return bytes;
}

function init(): number { return 0; }
function policy(q: {capacity:number, self:string, peers:unknown, text:string}) {
  const peers = readPeers(q.peers, q.self, q.capacity);
  return { capacity:validCapacity(q.capacity), chat:validChat(q.text),
           members:peers === null ? null : peers.map(display) };
}
