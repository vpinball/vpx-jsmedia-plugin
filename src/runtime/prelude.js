// license:GPLv3+

(function () {
'use strict';

const N = globalThis.__native;
const G = globalThis;
const BASE = 'jsrt://app/';
const epoch = Date.now();
let frameNow = 0;

G.window = G;
G.self = G;
Date.now = () => epoch + frameNow;

const fmt = (a) => {
   if (typeof a === 'string') return a;
   if (a instanceof Error) return a.stack ? `${a.name}: ${a.message}\n${a.stack}` : `${a.name}: ${a.message}`;
   if (typeof a === 'object' && a !== null) {
      try { return JSON.stringify(a); } catch { return String(a); }
   }
   return String(a);
};
const out = (level) => (...a) => N.log(level, a.map(fmt).join(' '));
G.console = {
   log: out(1), info: out(1), debug: out(0), warn: out(2), error: out(3), trace: out(0), dir: out(1), table: out(1),
   assert: (c, ...a) => { if (!c) N.log(3, 'Assertion failed: ' + a.map(fmt).join(' ')); },
   group() {}, groupCollapsed() {}, groupEnd() {}, time() {}, timeEnd() {}, timeLog() {}, count() {}, countReset() {},
};
const reportError = (e) => N.log(3, fmt(e));
G.reportError = reportError;

class DOMException extends Error {
   constructor(message = '', name = 'Error') { super(message); this.name = name; }
}
G.DOMException = DOMException;

class Event {
   constructor(type, init = {}) {
      this.type = type;
      this.bubbles = !!init.bubbles;
      this.cancelable = !!init.cancelable;
      this.defaultPrevented = false;
      this.target = null;
      this.currentTarget = null;
      this.timeStamp = frameNow;
      this.isTrusted = false;
   }
   preventDefault() { this.defaultPrevented = true; }
   stopPropagation() { this._stop = true; }
   stopImmediatePropagation() { this._stop = this._stopNow = true; }
   composedPath() { return this.target ? [this.target] : []; }
}
class CustomEvent extends Event {
   constructor(type, init = {}) { super(type, init); this.detail = init.detail ?? null; }
}
class MessageEvent extends Event {
   constructor(type, init = {}) { super(type, init); this.data = init.data; }
}
class KeyboardEvent extends Event {
   constructor(type, init = {}) {
      super(type, init);
      this.key = init.key ?? '';
      this.code = init.code ?? '';
      this.repeat = !!init.repeat;
      this.shiftKey = !!init.shiftKey;
      this.ctrlKey = !!init.ctrlKey;
      this.altKey = !!init.altKey;
      this.metaKey = !!init.metaKey;
      this.location = 0;
   }
   getModifierState() { return false; }
}
class PointerEvent extends Event {
   constructor(type, init = {}) {
      super(type, init);
      Object.assign(this, { clientX: 0, clientY: 0, x: 0, y: 0, button: 0, buttons: 0, pointerId: 1, pointerType: 'mouse', isPrimary: true }, init);
   }
}
class EventTarget {
   addEventListener(type, fn, opts) {
      if (!fn) return;
      const m = this.__l ??= new Map();
      let a = m.get(type);
      if (!a) m.set(type, a = []);
      if (!a.some((e) => e.fn === fn)) a.push({ fn, once: typeof opts === 'object' && !!opts?.once });
   }
   removeEventListener(type, fn) {
      const a = this.__l?.get(type);
      if (!a) return;
      const i = a.findIndex((e) => e.fn === fn);
      if (i >= 0) a.splice(i, 1);
   }
   dispatchEvent(ev) {
      ev.target ??= this;
      ev.currentTarget = this;
      const h = this['on' + ev.type];
      if (typeof h === 'function') {
         try { h.call(this, ev); } catch (e) { reportError(e); }
      }
      const a = this.__l?.get(ev.type);
      if (a) {
         for (const e of [...a]) {
            if (e.once) this.removeEventListener(ev.type, e.fn);
            try {
               if (typeof e.fn === 'function') e.fn.call(this, ev);
               else e.fn.handleEvent(ev);
            } catch (err) { reportError(err); }
            if (ev._stopNow) break;
         }
      }
      return !ev.defaultPrevented;
   }
}
Object.assign(G, { Event, CustomEvent, MessageEvent, KeyboardEvent, PointerEvent, MouseEvent: PointerEvent, UIEvent: Event, FocusEvent: Event, ErrorEvent: Event, EventTarget });
for (const k of ['addEventListener', 'removeEventListener', 'dispatchEvent'])
   G[k] = EventTarget.prototype[k].bind(G);

const timers = new Map();
let timerId = 0;
const addTimer = (fn, ms, args, repeat) => {
   const id = ++timerId;
   ms = Math.max(0, +ms || 0);
   timers.set(id, { fn, args, at: frameNow + ms, ms, repeat });
   return id;
};
G.setTimeout = (fn, ms, ...args) => addTimer(fn, ms, args, false);
G.setInterval = (fn, ms, ...args) => addTimer(fn, ms, args, true);
G.clearTimeout = G.clearInterval = (id) => { timers.delete(id); };
let rafId = 0;
let rafs = new Map();
G.requestAnimationFrame = (fn) => { rafs.set(++rafId, fn); return rafId; };
G.cancelAnimationFrame = (id) => { rafs.delete(id); };
G.requestIdleCallback = (fn) => addTimer(() => fn({ didTimeout: false, timeRemaining: () => 5 }), 1, [], false);
G.cancelIdleCallback = G.clearTimeout;
G.queueMicrotask = (fn) => { Promise.resolve().then(fn).catch(reportError); };
G.structuredClone = (v) => (v === undefined ? undefined : JSON.parse(JSON.stringify(v)));

G.performance = {
   timeOrigin: epoch,
   now: () => frameNow,
   mark() {}, measure() {}, clearMarks() {}, clearMeasures() {},
   getEntriesByName: () => [], getEntriesByType: () => [], getEntries: () => [],
};

class TextEncoder {
   get encoding() { return 'utf-8'; }
   encode(s = '') { return new Uint8Array(N.utf8Encode(String(s))); }
   encodeInto(s, dest) {
      const b = this.encode(s);
      const n = Math.min(b.length, dest.length);
      dest.set(b.subarray(0, n));
      return { read: s.length, written: n };
   }
}
class TextDecoder {
   constructor(label = 'utf-8') { this.encoding = String(label).toLowerCase(); }
   decode(b) {
      if (!b) return '';
      if (this.encoding === 'utf-16le' || this.encoding === 'utf-16') {
         const v = ArrayBuffer.isView(b) ? new Uint16Array(b.buffer, b.byteOffset, b.byteLength >> 1) : new Uint16Array(b);
         let s = '';
         for (let i = 0; i < v.length; i += 8192) s += String.fromCharCode.apply(null, v.subarray(i, i + 8192));
         return s;
      }
      return N.utf8Decode(b);
   }
}
G.TextEncoder = TextEncoder;
G.TextDecoder = TextDecoder;

if (typeof G.Intl === 'undefined') {
   const group = (int, sep) => int.replace(/\B(?=(\d{3})+(?!\d))/g, sep);
   class NumberFormat {
      constructor(locale, opts = {}) {
         this._o = { useGrouping: true, minimumFractionDigits: 0, maximumFractionDigits: opts.style === 'percent' ? 0 : 3, ...opts };
         if (opts.minimumFractionDigits > this._o.maximumFractionDigits && opts.maximumFractionDigits === undefined) this._o.maximumFractionDigits = opts.minimumFractionDigits;
      }
      format(n) {
         const o = this._o;
         n = Number(n);
         if (!Number.isFinite(n)) return String(n);
         if (o.style === 'percent') n *= 100;
         let s = Math.abs(n).toFixed(o.maximumFractionDigits);
         if (s.includes('.')) {
            s = s.replace(/0+$/, '');
            const [i, f = ''] = s.split('.');
            s = f.length < o.minimumFractionDigits ? i + '.' + f.padEnd(o.minimumFractionDigits, '0') : f ? i + '.' + f : i;
         }
         let [i, f] = s.split('.');
         if (o.minimumIntegerDigits) i = i.padStart(o.minimumIntegerDigits, '0');
         if (o.useGrouping !== false) i = group(i, ',');
         let r = (n < 0 && Number(s) !== 0 ? '-' : '') + i + (f ? '.' + f : '');
         if (o.style === 'percent') r += '%';
         if (o.style === 'currency') r = (o.currency === 'USD' ? '$' : (o.currency ?? '') + ' ') + r;
         return r;
      }
      formatToParts(n) { return [{ type: 'literal', value: this.format(n) }]; }
      resolvedOptions() { return { locale: 'en-US', ...this._o }; }
   }
   class Segmenter {
      constructor(locale, opts = {}) { this._g = opts.granularity ?? 'grapheme'; }
      segment(s) {
         s = String(s);
         const parts = this._g === 'word' ? s.split(/(\s+)/).filter(Boolean) : [...s];
         let index = 0;
         return parts.map((segment) => { const r = { segment, index, input: s, isWordLike: /\w/.test(segment) }; index += segment.length; return r; });
      }
   }
   class DateTimeFormat {
      constructor(locale, opts = {}) { this._o = opts; }
      format(d) { return new Date(d ?? Date.now()).toISOString(); }
      resolvedOptions() { return { locale: 'en-US', timeZone: 'UTC' }; }
   }
   class Collator {
      compare(a, b) { return a < b ? -1 : a > b ? 1 : 0; }
   }
   class PluralRules {
      select(n) { return n === 1 ? 'one' : 'other'; }
   }
   G.Intl = { NumberFormat, Segmenter, DateTimeFormat, Collator, PluralRules, getCanonicalLocales: () => ['en-US'] };
   Number.prototype.toLocaleString = function (locale, opts) { return new NumberFormat(locale, opts).format(this); };
}

const B64 = 'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/';
const B64I = new Map([...B64].map((c, i) => [c, i]));
G.btoa = (s) => {
   s = String(s);
   let r = '';
   for (let i = 0; i < s.length; i += 3) {
      const a = s.charCodeAt(i), b = s.charCodeAt(i + 1), c = s.charCodeAt(i + 2);
      const n = (a << 16) | ((b || 0) << 8) | (c || 0);
      r += B64[(n >> 18) & 63] + B64[(n >> 12) & 63] + (i + 1 < s.length ? B64[(n >> 6) & 63] : '=') + (i + 2 < s.length ? B64[n & 63] : '=');
   }
   return r;
};
const b64Bytes = (s) => {
   s = String(s).replace(/[^A-Za-z0-9+/]/g, '');
   const out = new Uint8Array((s.length * 3) >> 2);
   let o = 0;
   for (let i = 0; i < s.length; i += 4) {
      const n = (B64I.get(s[i]) << 18) | (B64I.get(s[i + 1]) << 12) | ((B64I.get(s[i + 2]) ?? 0) << 6) | (B64I.get(s[i + 3]) ?? 0);
      if (o < out.length) out[o++] = (n >> 16) & 255;
      if (o < out.length) out[o++] = (n >> 8) & 255;
      if (o < out.length) out[o++] = n & 255;
   }
   return out;
};
G.atob = (s) => {
   const b = b64Bytes(s);
   let r = '';
   for (let i = 0; i < b.length; i += 8192) r += String.fromCharCode.apply(null, b.subarray(i, i + 8192));
   return r;
};

class URLSearchParams {
   constructor(init = '') {
      this._p = [];
      if (typeof init === 'string') {
         for (const part of init.replace(/^\?/, '').split('&')) {
            if (!part) continue;
            const i = part.indexOf('=');
            const dec = (x) => decodeURIComponent(x.replace(/\+/g, ' '));
            this._p.push(i < 0 ? [dec(part), ''] : [dec(part.slice(0, i)), dec(part.slice(i + 1))]);
         }
      } else if (init) {
         for (const [k, v] of (Array.isArray(init) ? init : Object.entries(init))) this._p.push([String(k), String(v)]);
      }
   }
   get(k) { const e = this._p.find((p) => p[0] === k); return e ? e[1] : null; }
   getAll(k) { return this._p.filter((p) => p[0] === k).map((p) => p[1]); }
   has(k) { return this._p.some((p) => p[0] === k); }
   set(k, v) { this.delete(k); this._p.push([k, String(v)]); }
   append(k, v) { this._p.push([k, String(v)]); }
   delete(k) { this._p = this._p.filter((p) => p[0] !== k); }
   forEach(fn) { this._p.forEach((p) => fn(p[1], p[0], this)); }
   entries() { return this._p[Symbol.iterator](); }
   [Symbol.iterator]() { return this._p[Symbol.iterator](); }
   toString() { return this._p.map(([k, v]) => encodeURIComponent(k) + '=' + encodeURIComponent(v)).join('&'); }
}
const blobs = new Map();
let blobId = 0;
const normalizePath = (p) => {
   const out = [];
   for (const s of p.split('/')) {
      if (s === '..') { if (out.length > 1) out.pop(); }
      else if (s !== '.') out.push(s);
   }
   if (p.endsWith('/.') || p.endsWith('/..')) out.push('');
   return out.join('/');
};
class URL {
   constructor(url, base) {
      url = String(url).trim();
      const m = /^([a-zA-Z][a-zA-Z0-9+.-]*):(.*)$/.exec(url);
      if (m) {
         this._set(m[1].toLowerCase(), m[2]);
      } else {
         if (base === undefined) throw new TypeError('Invalid URL: ' + url);
         const b = base instanceof URL ? base : new URL(base);
         if (url.startsWith('//')) this._set(b._scheme, url);
         else if (url.startsWith('/')) this._set(b._scheme, '//' + b.host + url);
         else if (url.startsWith('?')) this._set(b._scheme, '//' + b.host + b.pathname + url);
         else if (url.startsWith('#')) this._set(b._scheme, '//' + b.host + b.pathname + b.search + url);
         else if (url === '') this._set(b._scheme, '//' + b.host + b.pathname + b.search);
         else this._set(b._scheme, '//' + b.host + b.pathname.replace(/[^/]*$/, '') + url);
      }
   }
   _set(scheme, rest) {
      this._scheme = scheme;
      let hash = '', search = '';
      let i = rest.indexOf('#');
      if (i >= 0) { hash = rest.slice(i); rest = rest.slice(0, i); }
      i = rest.indexOf('?');
      if (i >= 0) { search = rest.slice(i); rest = rest.slice(0, i); }
      this._opaque = !rest.startsWith('//');
      if (this._opaque) {
         this.host = '';
         this.pathname = rest;
      } else {
         rest = rest.slice(2);
         const j = rest.indexOf('/');
         this.host = (j < 0 ? rest : rest.slice(0, j)).toLowerCase();
         this.pathname = normalizePath(j < 0 ? '/' : rest.slice(j));
      }
      this.search = search === '?' ? '' : search;
      this.hash = hash === '#' ? '' : hash;
   }
   get protocol() { return this._scheme + ':'; }
   get hostname() { return this.host.replace(/:\d+$/, ''); }
   get port() { const m = /:(\d+)$/.exec(this.host); return m ? m[1] : ''; }
   get origin() { return this._opaque ? 'null' : this.protocol + '//' + this.host; }
   get href() { return this.protocol + (this._opaque ? '' : '//' + this.host) + this.pathname + this.search + this.hash; }
   get searchParams() { return new URLSearchParams(this.search); }
   get username() { return ''; }
   get password() { return ''; }
   toString() { return this.href; }
   toJSON() { return this.href; }
   static createObjectURL(blob) { const u = 'blob:jsrt/' + (++blobId); blobs.set(u, blob); return u; }
   static revokeObjectURL(u) { blobs.delete(u); }
   static canParse(u, b) { try { new URL(u, b); return true; } catch { return false; } }
}
G.URL = URL;
G.URLSearchParams = URLSearchParams;

const toBytes = (part) => {
   if (part instanceof Blob) return part._bytes;
   if (part instanceof ArrayBuffer) return new Uint8Array(part);
   if (ArrayBuffer.isView(part)) return new Uint8Array(part.buffer, part.byteOffset, part.byteLength);
   return new Uint8Array(N.utf8Encode(String(part)));
};
class Blob {
   constructor(parts = [], opts = {}) {
      const chunks = parts.map(toBytes);
      const size = chunks.reduce((s, c) => s + c.length, 0);
      const bytes = new Uint8Array(size);
      let o = 0;
      for (const c of chunks) { bytes.set(c, o); o += c.length; }
      this._bytes = bytes;
      this.type = String(opts.type ?? '').toLowerCase();
   }
   get size() { return this._bytes.length; }
   async arrayBuffer() { return this._bytes.slice().buffer; }
   async bytes() { return this._bytes.slice(); }
   async text() { return N.utf8Decode(this._bytes); }
   slice(a = 0, b = this.size, type = '') { return new Blob([this._bytes.slice(a, b)], { type }); }
}
class File extends Blob {
   constructor(parts, name, opts = {}) { super(parts, opts); this.name = name; this.lastModified = Date.now(); }
}
G.Blob = Blob;
G.File = File;

class Headers {
   constructor(init) {
      this._h = new Map();
      if (init) for (const [k, v] of (init instanceof Headers ? init._h : Array.isArray(init) ? init : Object.entries(init))) this._h.set(k.toLowerCase(), String(v));
   }
   get(k) { return this._h.get(String(k).toLowerCase()) ?? null; }
   has(k) { return this._h.has(String(k).toLowerCase()); }
   set(k, v) { this._h.set(String(k).toLowerCase(), String(v)); }
   append(k, v) { this.set(k, v); }
   delete(k) { this._h.delete(String(k).toLowerCase()); }
   forEach(fn) { this._h.forEach((v, k) => fn(v, k, this)); }
   entries() { return this._h.entries(); }
   [Symbol.iterator]() { return this._h.entries(); }
}
class Response {
   constructor(body = null, init = {}) {
      this._bytes = body == null ? new Uint8Array(0) : toBytes(body);
      this.status = init.status ?? 200;
      this.statusText = init.statusText ?? '';
      this.ok = this.status >= 200 && this.status < 300;
      this.headers = new Headers(init.headers);
      this.url = init.url ?? '';
      this.type = 'basic';
      this.redirected = false;
      this.bodyUsed = false;
   }
   async arrayBuffer() { return this._bytes.slice().buffer; }
   async bytes() { return this._bytes.slice(); }
   async text() { return N.utf8Decode(this._bytes); }
   async json() { return JSON.parse(N.utf8Decode(this._bytes)); }
   async blob() { return new Blob([this._bytes], { type: this.headers.get('content-type') ?? '' }); }
   clone() { return new Response(this._bytes, this); }
}
class Request {
   constructor(input, init = {}) { this.url = typeof input === 'string' ? input : input.url; this.method = init.method ?? 'GET'; this.headers = new Headers(init.headers); }
}
G.Headers = Headers;
G.Response = Response;
G.Request = Request;

const MIME = { png: 'image/png', jpg: 'image/jpeg', jpeg: 'image/jpeg', webp: 'image/webp', gif: 'image/gif', json: 'application/json', js: 'text/javascript', mjs: 'text/javascript', css: 'text/css', html: 'text/html', txt: 'text/plain', svg: 'image/svg+xml', ttf: 'font/ttf', otf: 'font/otf', woff: 'font/woff', woff2: 'font/woff2', mp3: 'audio/mpeg', ogg: 'audio/ogg', wav: 'audio/wav', mp4: 'video/mp4', webm: 'video/webm', fnt: 'text/plain', xml: 'text/xml', wgsl: 'text/plain' };
const mimeOf = (p) => MIME[(/\.([a-z0-9]+)$/i.exec(p)?.[1] ?? '').toLowerCase()] ?? 'application/octet-stream';
const fetchSync = (url) => {
   url = String(url);
   if (url.startsWith('data:')) {
      const c = url.indexOf(',');
      const meta = url.slice(5, c);
      const data = url.slice(c + 1);
      const bytes = meta.endsWith(';base64') ? b64Bytes(data) : new Uint8Array(N.utf8Encode(decodeURIComponent(data)));
      return new Response(bytes, { url, headers: { 'content-type': meta.replace(/;base64$/, '') || 'text/plain' } });
   }
   if (url.startsWith('blob:')) {
      const b = blobs.get(url);
      return b ? new Response(b._bytes, { url, headers: { 'content-type': b.type } }) : new Response(null, { status: 404, url });
   }
   const u = new URL(url, document.baseURI);
   if (u._scheme !== 'jsrt') throw new TypeError('fetch: unsupported url ' + u.href);
   const path = decodeURIComponent(u.pathname).replace(/^\/+/, '');
   const buf = N.readFile(path);
   if (!buf) return new Response(null, { status: 404, statusText: 'Not Found', url: u.href });
   return new Response(buf, { url: u.href, headers: { 'content-type': mimeOf(path) } });
};
G.fetch = async (input) => fetchSync(typeof input === 'string' ? input : input instanceof URL ? input.href : input.url);

class Storage {
   constructor() { this._m = new Map(); }
   get length() { return this._m.size; }
   key(i) { return [...this._m.keys()][i] ?? null; }
   getItem(k) { return this._m.has(String(k)) ? this._m.get(String(k)) : null; }
   setItem(k, v) { this._m.set(String(k), String(v)); }
   removeItem(k) { this._m.delete(String(k)); }
   clear() { this._m.clear(); }
}
G.Storage = Storage;
G.localStorage = new Storage();
G.sessionStorage = new Storage();

const classList = (el) => {
   const names = () => new Set(String(el.className ?? '').split(/\s+/).filter(Boolean));
   const edit = (change) => { const s = names(); change(s); el.className = [...s].join(' '); };
   return {
      add(...c) { edit((s) => c.forEach((x) => s.add(x))); },
      remove(...c) { edit((s) => c.forEach((x) => s.delete(x))); },
      toggle(c, force) { const on = force ?? !names().has(c); on ? this.add(c) : this.remove(c); return on; },
      contains(c) { return names().has(c); },
   };
};
class Node extends EventTarget {}
class Element extends Node {
   constructor(tag) {
      super();
      this.tagName = this.nodeName = String(tag).toUpperCase();
      this.localName = String(tag).toLowerCase();
      this.nodeType = 1;
      this.style = {};
      this.children = [];
      this.childNodes = this.children;
      this.parentNode = this.parentElement = null;
      this.id = '';
      this.className = '';
      this.classList = classList(this);
      this.attributes = {};
      this.dataset = {};
      this._text = '';
   }
   get ownerDocument() { return document; }
   get isConnected() { let n = this; while (n.parentNode) n = n.parentNode; return n === document.documentElement; }
   get firstChild() { return this.children[0] ?? null; }
   get lastChild() { return this.children[this.children.length - 1] ?? null; }
   get firstElementChild() { return this.firstChild; }
   appendChild(c) {
      c.parentNode?.removeChild(c);
      c.parentNode = c.parentElement = this;
      this.children.push(c);
      return c;
   }
   append(...cs) { cs.forEach((c) => typeof c === 'object' && this.appendChild(c)); }
   prepend(...cs) { cs.reverse().forEach((c) => { this.appendChild(c); this.children.unshift(this.children.pop()); }); }
   insertBefore(c, ref) {
      this.appendChild(c);
      const i = ref ? this.children.indexOf(ref) : -1;
      if (i >= 0) { this.children.pop(); this.children.splice(i, 0, c); }
      return c;
   }
   removeChild(c) {
      const i = this.children.indexOf(c);
      if (i >= 0) this.children.splice(i, 1);
      c.parentNode = c.parentElement = null;
      return c;
   }
   replaceChild(n, o) { this.insertBefore(n, o); this.removeChild(o); return o; }
   remove() { this.parentNode?.removeChild(this); }
   contains(n) { for (; n; n = n.parentNode) if (n === this) return true; return false; }
   cloneNode() { return document.createElement(this.localName); }
   setAttribute(n, v) { this.attributes[n] = String(v); if (n === 'id') this.id = String(v); if (n === 'class') this.className = String(v); }
   getAttribute(n) { return n === 'id' ? this.id || null : this.attributes[n] ?? null; }
   hasAttribute(n) { return n in this.attributes; }
   removeAttribute(n) { delete this.attributes[n]; }
   getBoundingClientRect() {
      const w = this.width ?? G.innerWidth, h = this.height ?? G.innerHeight;
      return { x: 0, y: 0, left: 0, top: 0, right: w, bottom: h, width: w, height: h };
   }
   get clientWidth() { return this.width ?? G.innerWidth; }
   get clientHeight() { return this.height ?? G.innerHeight; }
   get offsetWidth() { return this.clientWidth; }
   get offsetHeight() { return this.clientHeight; }
   get textContent() { return this._text; }
   set textContent(v) { this._text = String(v); }
   get innerText() { return this._text; }
   set innerText(v) { this._text = String(v); }
   get innerHTML() { return this._text; }
   set innerHTML(v) { this._text = String(v); if (v === '') this.children.length = 0; }
   querySelector(sel) { return querySelect(this, sel, true)[0] ?? null; }
   querySelectorAll(sel) { return querySelect(this, sel, false); }
   getElementsByTagName(t) { return querySelect(this, t, false); }
   getElementsByClassName(c) { return querySelect(this, '.' + c, false); }
   focus() {}
   blur() {}
   click() {}
   matches(sel) { return matchSel(this, sel); }
   closest(sel) { for (let n = this; n; n = n.parentNode) if (n.matches?.(sel)) return n; return null; }
   setPointerCapture() {}
   releasePointerCapture() {}
   requestFullscreen() { return Promise.resolve(); }
}
const matchSel = (el, sel) => {
   sel = sel.trim();
   if (sel.startsWith('#')) return el.id === sel.slice(1);
   if (sel.startsWith('.')) return el.classList.contains(sel.slice(1));
   return el.localName === sel.toLowerCase();
};
const querySelect = (root, sel, first) => {
   const res = [];
   const walk = (n) => {
      for (const c of n.children) {
         if (matchSel(c, sel)) { res.push(c); if (first) return true; }
         if (walk(c)) return true;
      }
      return false;
   };
   walk(root);
   return res;
};
class HTMLElement extends Element {}
Object.assign(G, { Node, Element, HTMLElement, HTMLDivElement: HTMLElement, HTMLBodyElement: HTMLElement });

class ImageData {
   constructor(a, b, c) {
      if (typeof a === 'number') { this.width = a; this.height = b; this.data = new Uint8ClampedArray(a * b * 4); }
      else { this.data = a; this.width = b; this.height = c ?? (a.length / 4 / b); }
      this.colorSpace = 'srgb';
   }
}
G.ImageData = ImageData;

class ImageBitmap {
   constructor(w, h, pixels) { this.width = w; this.height = h; this.__pixels = pixels; }
   close() { this.__pixels = null; this.width = this.height = 0; }
}
G.ImageBitmap = ImageBitmap;

const decodeBytes = (bytes, what) => {
   const d = N.decodeImage(bytes);
   if (!d) throw new DOMException('Unable to decode image ' + (what ?? ''), 'InvalidStateError');
   return d;
};
class HTMLImageElement extends HTMLElement {
   constructor(w, h) {
      super('img');
      this.width = w ?? 0;
      this.height = h ?? 0;
      this.naturalWidth = this.naturalHeight = 0;
      this.complete = false;
      this.crossOrigin = null;
      this.decoding = 'auto';
      this._src = '';
   }
   get src() { return this._src; }
   set src(v) {
      this._src = String(v);
      this.complete = false;
      const url = this._src;
      Promise.resolve().then(() => {
         const r = fetchSync(url);
         if (!r.ok) throw new Error('Image not found: ' + url);
         const d = decodeBytes(r._bytes, url);
         if (url !== this._src) return;
         this.__pixels = d.data;
         this.naturalWidth = d.width;
         this.naturalHeight = d.height;
         if (!this.width) this.width = d.width;
         if (!this.height) this.height = d.height;
         this.complete = true;
         this.dispatchEvent(new Event('load'));
      }).catch((e) => {
         this.complete = true;
         N.log(2, String(e?.message ?? e));
         this.dispatchEvent(new Event('error'));
      });
   }
   decode() {
      return this.complete && this.__pixels ? Promise.resolve() : new Promise((res, rej) => {
         this.addEventListener('load', () => res(), { once: true });
         this.addEventListener('error', () => rej(new DOMException('decode failed', 'EncodingError')), { once: true });
      });
   }
}
G.HTMLImageElement = HTMLImageElement;
G.Image = HTMLImageElement;

const pixelsOf = (src) => {
   if (src instanceof ImageBitmap || src instanceof HTMLImageElement) return { w: src.naturalWidth || src.width, h: src.naturalHeight || src.height, data: src.__pixels };
   if (src instanceof ImageData) return { w: src.width, h: src.height, data: src.data.buffer };
   if (src instanceof HTMLCanvasElement && src._kind === '2d') return { w: src.width, h: src.height, data: N.surfaceGetImageData(src._ctx._s, 0, 0, src.width, src.height) };
   return null;
};
G.createImageBitmap = async (src, a, b, c, d) => {
   let p;
   if (src instanceof Blob) {
      const img = decodeBytes(src._bytes);
      p = { w: img.width, h: img.height, data: img.data };
   } else {
      p = pixelsOf(src);
      if (!p) throw new TypeError('createImageBitmap: unsupported source');
   }
   if (typeof a === 'number') {
      const out = new Uint8Array(c * d * 4);
      const s = new Uint8Array(p.data);
      for (let y = 0; y < d; y++) {
         const sy = b + y;
         if (sy < 0 || sy >= p.h) continue;
         for (let x = 0; x < c; x++) {
            const sx = a + x;
            if (sx < 0 || sx >= p.w) continue;
            const si = (sy * p.w + sx) * 4, di = (y * c + x) * 4;
            out[di] = s[si]; out[di + 1] = s[si + 1]; out[di + 2] = s[si + 2]; out[di + 3] = s[si + 3];
         }
      }
      return new ImageBitmap(c, d, out.buffer);
   }
   return new ImageBitmap(p.w, p.h, p.data);
};

const NAMED = {
   transparent: [0, 0, 0, 0], black: [0, 0, 0, 1], white: [255, 255, 255, 1], red: [255, 0, 0, 1], green: [0, 128, 0, 1], lime: [0, 255, 0, 1],
   blue: [0, 0, 255, 1], yellow: [255, 255, 0, 1], cyan: [0, 255, 255, 1], aqua: [0, 255, 255, 1], magenta: [255, 0, 255, 1], fuchsia: [255, 0, 255, 1],
   gray: [128, 128, 128, 1], grey: [128, 128, 128, 1], silver: [192, 192, 192, 1], maroon: [128, 0, 0, 1], olive: [128, 128, 0, 1], purple: [128, 0, 128, 1],
   teal: [0, 128, 128, 1], navy: [0, 0, 128, 1], orange: [255, 165, 0, 1], pink: [255, 192, 203, 1], gold: [255, 215, 0, 1], darkgray: [169, 169, 169, 1],
   lightgray: [211, 211, 211, 1], hotpink: [255, 105, 180, 1], deepskyblue: [0, 191, 255, 1], crimson: [220, 20, 60, 1], violet: [238, 130, 238, 1], indigo: [75, 0, 130, 1],
};
const colorCache = new Map();
const parseColor = (s) => {
   s = String(s).trim().toLowerCase();
   let c = colorCache.get(s);
   if (c) return c;
   let r = 0, g = 0, b = 0, a = 1, m;
   if (s[0] === '#') {
      const h = s.slice(1);
      const x = (i, n) => parseInt(h.substr(i, n), 16) * (n === 1 ? 17 : 1);
      if (h.length === 3 || h.length === 4) { r = x(0, 1); g = x(1, 1); b = x(2, 1); if (h.length === 4) a = x(3, 1) / 255; }
      else if (h.length === 6 || h.length === 8) { r = x(0, 2); g = x(2, 2); b = x(4, 2); if (h.length === 8) a = x(6, 2) / 255; }
   } else if ((m = /^rgba?\(([^)]*)\)$/.exec(s))) {
      const p = m[1].split(/[\s,/]+/).filter(Boolean);
      const ch = (v) => (v.endsWith('%') ? parseFloat(v) * 2.55 : parseFloat(v));
      r = ch(p[0]); g = ch(p[1]); b = ch(p[2]);
      if (p[3] !== undefined) a = p[3].endsWith('%') ? parseFloat(p[3]) / 100 : parseFloat(p[3]);
   } else if ((m = /^hsla?\(([^)]*)\)$/.exec(s))) {
      const p = m[1].split(/[\s,/]+/).filter(Boolean);
      const h = parseFloat(p[0]) / 360, sat = parseFloat(p[1]) / 100, l = parseFloat(p[2]) / 100;
      const f = (n) => { const k = (n + h * 12) % 12; return l - sat * Math.min(l, 1 - l) * Math.max(-1, Math.min(k - 3, 9 - k, 1)); };
      r = f(0) * 255; g = f(8) * 255; b = f(4) * 255;
      if (p[3] !== undefined) a = p[3].endsWith('%') ? parseFloat(p[3]) / 100 : parseFloat(p[3]);
   } else if (NAMED[s]) {
      [r, g, b, a] = NAMED[s];
   } else {
      return null;
   }
   c = [r / 255, g / 255, b / 255, Math.max(0, Math.min(1, a))];
   if (colorCache.size > 512) colorCache.clear();
   colorCache.set(s, c);
   return c;
};

class CanvasGradient {
   constructor(kind, args) { this._kind = kind; this._args = args; this._stops = []; this._paint = null; }
   addColorStop(o, color) {
      const c = parseColor(color);
      if (!c) throw new DOMException('Invalid color ' + color, 'SyntaxError');
      this._stops.push([+o, ...c]);
      this._stops.sort((x, y) => x[0] - y[0]);
      this._paint = null;
   }
   _encode() {
      if (this._paint) return this._paint;
      const head = this._kind === 'linear' ? [1, ...this._args] : [2, ...this._args];
      const p = new Float32Array(head.length + 1 + this._stops.length * 5);
      p.set(head);
      p[head.length] = this._stops.length;
      this._stops.forEach((s, i) => p.set(s, head.length + 1 + i * 5));
      return (this._paint = p);
   }
}
class CanvasPattern {
   constructor(image, repetition) { this._image = image; this._rep = repetition; }
   setTransform() {}
}
G.CanvasGradient = CanvasGradient;
G.CanvasPattern = CanvasPattern;

const solidCache = new Map();
const encodePaint = (style) => {
   if (style instanceof CanvasGradient) return style._encode();
   if (style instanceof CanvasPattern) return new Float32Array([0, 0, 0, 0, 1]);
   let p = solidCache.get(style);
   if (!p) {
      const c = parseColor(style) ?? [0, 0, 0, 1];
      p = new Float32Array([0, c[0], c[1], c[2], c[3]]);
      if (solidCache.size > 512) solidCache.clear();
      solidCache.set(style, p);
   }
   return p;
};

const fontCache = new Map();
const GENERIC = new Set(['serif', 'sans-serif', 'monospace', 'cursive', 'fantasy', 'system-ui', 'ui-sans-serif', 'ui-serif', 'ui-monospace', '-apple-system']);
const parseFont = (s) => {
   let f = fontCache.get(s);
   if (f) return f;
   const m = /^\s*((?:(?:normal|italic|oblique|bold|bolder|lighter|small-caps|\d{3})\s+)*)([\d.]+)(px|pt|em|rem)?(?:\/\S+)?\s+(.+)$/i.exec(s);
   let size = 10, weight = 400, italic = false, families = 'sans-serif';
   if (m) {
      for (const t of m[1].toLowerCase().split(/\s+/)) {
         if (t === 'bold' || t === 'bolder') weight = 700;
         else if (t === 'lighter') weight = 300;
         else if (t === 'italic' || t === 'oblique') italic = true;
         else if (/^\d{3}$/.test(t)) weight = +t;
      }
      size = parseFloat(m[2]) * (m[3] === 'pt' ? 4 / 3 : m[3] === 'em' || m[3] === 'rem' ? 16 : 1);
      families = m[4];
   }
   const list = families.split(',').map((x) => x.trim().replace(/^['"]|['"]$/g, '')).filter(Boolean);
   const id = N.fontFind(list.filter((x) => !GENERIC.has(x.toLowerCase())).join('\n'), weight, italic);
   const metrics = N.fontMetrics(id, size);
   f = { id, size, weight, italic, ascent: metrics[0], descent: metrics[1], embolden: weight >= 600 && metrics[2] < 600 ? size / 36 : 0, skew: italic && !metrics[3] ? 0.2 : 0 };
   if (fontCache.size > 256) fontCache.clear();
   fontCache.set(s, f);
   return f;
};
const fontsChanged = () => fontCache.clear();

const baselineShift = (f, baseline) => {
   const em = f.ascent + f.descent;
   const a = em > 0 ? f.size * f.ascent / em : f.size * 0.8;
   const d = f.size - a;
   switch (baseline) {
      case 'top': return a;
      case 'hanging': return a * 0.8;
      case 'middle': return (a - d) / 2;
      case 'bottom': case 'ideographic': return -d;
      default: return 0;
   }
};

class TextMetrics {}
const COMPOSITE = { 'source-over': 0, copy: 1, 'destination-out': 2, lighter: 3, 'destination-in': 4, 'source-atop': 0, 'destination-over': 5 };

const multiply = (m, a, b, c, d, e, f) => [
   m[0] * a + m[2] * b, m[1] * a + m[3] * b,
   m[0] * c + m[2] * d, m[1] * c + m[3] * d,
   m[0] * e + m[2] * f + m[4], m[1] * e + m[3] * f + m[5],
];

class CanvasRenderingContext2D {
   constructor(canvas, opts = {}) {
      this.canvas = canvas;
      this._s = N.surfaceCreate(Math.max(0, canvas.width | 0), Math.max(0, canvas.height | 0));
      this._opaque = opts.alpha === false;
      this._reset();
   }
   _reset() {
      this._st = {
         fillStyle: '#000000', strokeStyle: '#000000', lineWidth: 1, lineJoin: 'miter', lineCap: 'butt', miterLimit: 10,
         font: '10px sans-serif', textAlign: 'start', textBaseline: 'alphabetic', direction: 'ltr', globalAlpha: 1,
         globalCompositeOperation: 'source-over', shadowColor: 'rgba(0, 0, 0, 0)', shadowBlur: 0, shadowOffsetX: 0, shadowOffsetY: 0,
         letterSpacing: '0px', wordSpacing: '0px', imageSmoothingEnabled: true, imageSmoothingQuality: 'low', filter: 'none',
         fontKerning: 'auto', textRendering: 'auto', lineDashOffset: 0, dash: [], m: [1, 0, 0, 1, 0, 0],
      };
      this._stack = [];
      this._path = [];
      this._cur = null;
   }
   _resize(w, h) { N.surfaceResize(this._s, w, h); this._reset(); }
   getContextAttributes() { return { alpha: !this._opaque, willReadFrequently: false }; }
   save() { this._stack.push({ ...this._st, m: this._st.m.slice(), dash: this._st.dash.slice() }); }
   restore() { if (this._stack.length) this._st = this._stack.pop(); }
   reset() { N.surfaceClear(this._s); this._reset(); }
   isContextLost() { return false; }
   scale(x, y) { this._st.m = multiply(this._st.m, x, 0, 0, y, 0, 0); }
   rotate(a) { const c = Math.cos(a), s = Math.sin(a); this._st.m = multiply(this._st.m, c, s, -s, c, 0, 0); }
   translate(x, y) { this._st.m = multiply(this._st.m, 1, 0, 0, 1, x, y); }
   transform(a, b, c, d, e, f) { this._st.m = multiply(this._st.m, a, b, c, d, e, f); }
   setTransform(a, b, c, d, e, f) {
      if (typeof a === 'object' && a) this._st.m = [a.a ?? a.m11 ?? 1, a.b ?? a.m12 ?? 0, a.c ?? a.m21 ?? 0, a.d ?? a.m22 ?? 1, a.e ?? a.m41 ?? 0, a.f ?? a.m42 ?? 0];
      else if (a === undefined) this._st.m = [1, 0, 0, 1, 0, 0];
      else this._st.m = [a, b, c, d, e, f];
   }
   resetTransform() { this._st.m = [1, 0, 0, 1, 0, 0]; }
   getTransform() { const [a, b, c, d, e, f] = this._st.m; return { a, b, c, d, e, f, m11: a, m12: b, m21: c, m22: d, m41: e, m42: f, is2D: true, isIdentity: a === 1 && b === 0 && c === 0 && d === 1 && e === 0 && f === 0 }; }
   setLineDash(d) { this._st.dash = [...d]; }
   getLineDash() { return this._st.dash.slice(); }
   _shadow() {
      const st = this._st;
      if (!st.shadowBlur && !st.shadowOffsetX && !st.shadowOffsetY) return null;
      const c = parseColor(st.shadowColor);
      if (!c || c[3] <= 0) return null;
      return new Float32Array([c[0], c[1], c[2], c[3], st.shadowBlur, st.shadowOffsetX, st.shadowOffsetY]);
   }
   _comp() { return COMPOSITE[this._st.globalCompositeOperation] ?? 0; }
   clearRect(x, y, w, h) { N.surfaceClearRect(this._s, x, y, w, h, this._st.m); }
   fillRect(x, y, w, h) {
      if (!w || !h) return;
      N.surfaceFillRect(this._s, x, y, w, h, this._st.m, encodePaint(this._st.fillStyle), this._st.globalAlpha, this._comp(), this._shadow());
   }
   strokeRect(x, y, w, h) {
      const p = this._path, cur = this._cur;
      this._path = [];
      this.rect(x, y, w, h);
      this.stroke();
      this._path = p;
      this._cur = cur;
   }
   _pt(x, y) { const m = this._st.m; return [m[0] * x + m[2] * y + m[4], m[1] * x + m[3] * y + m[5]]; }
   _scale() { const m = this._st.m; return Math.sqrt(Math.abs(m[0] * m[3] - m[1] * m[2])) || 1; }
   beginPath() { this._path = []; this._cur = null; }
   moveTo(x, y) { this._cur = [...this._pt(x, y)]; this._path.push(this._cur); this._start = [x, y]; this._last = [x, y]; }
   _ensure(x, y) { if (!this._cur) this.moveTo(x, y); }
   lineTo(x, y) { this._ensure(x, y); this._cur.push(...this._pt(x, y)); this._last = [x, y]; }
   closePath() { if (this._cur && this._start) { this._cur.closed = true; this.moveTo(...this._start); this._cur.virtual = true; } }
   _seg(n) { return Math.max(4, Math.min(256, Math.ceil(n))); }
   quadraticCurveTo(cx, cy, x, y) {
      this._ensure(cx, cy);
      const [x0, y0] = this._last;
      const n = this._seg((Math.hypot(cx - x0, cy - y0) + Math.hypot(x - cx, y - cy)) * this._scale() / 3);
      for (let i = 1; i <= n; i++) {
         const t = i / n, u = 1 - t;
         this._cur.push(...this._pt(u * u * x0 + 2 * u * t * cx + t * t * x, u * u * y0 + 2 * u * t * cy + t * t * y));
      }
      this._last = [x, y];
   }
   bezierCurveTo(c1x, c1y, c2x, c2y, x, y) {
      this._ensure(c1x, c1y);
      const [x0, y0] = this._last;
      const n = this._seg((Math.hypot(c1x - x0, c1y - y0) + Math.hypot(c2x - c1x, c2y - c1y) + Math.hypot(x - c2x, y - c2y)) * this._scale() / 3);
      for (let i = 1; i <= n; i++) {
         const t = i / n, u = 1 - t;
         const a = u * u * u, b = 3 * u * u * t, c = 3 * u * t * t, d = t * t * t;
         this._cur.push(...this._pt(a * x0 + b * c1x + c * c2x + d * x, a * y0 + b * c1y + c * c2y + d * y));
      }
      this._last = [x, y];
   }
   ellipse(x, y, rx, ry, rot, a0, a1, ccw) {
      let sweep = a1 - a0;
      if (!ccw && sweep < 0) sweep = sweep % (2 * Math.PI) + 2 * Math.PI;
      if (ccw && sweep > 0) sweep = sweep % (2 * Math.PI) - 2 * Math.PI;
      if (!ccw && a1 - a0 >= 2 * Math.PI) sweep = 2 * Math.PI;
      if (ccw && a0 - a1 >= 2 * Math.PI) sweep = -2 * Math.PI;
      const n = this._seg(Math.abs(sweep) * Math.max(rx, ry) * this._scale() / 2);
      const cr = Math.cos(rot), sr = Math.sin(rot);
      for (let i = 0; i <= n; i++) {
         const a = a0 + sweep * i / n;
         const ex = Math.cos(a) * rx, ey = Math.sin(a) * ry;
         const px = x + ex * cr - ey * sr, py = y + ex * sr + ey * cr;
         if (i === 0 && !this._cur) this.moveTo(px, py);
         else this.lineTo(px, py);
      }
   }
   arc(x, y, r, a0, a1, ccw) { this.ellipse(x, y, r, r, 0, a0, a1, ccw); }
   arcTo(x1, y1, x2, y2) { this.lineTo(x1, y1); this.lineTo(x2, y2); }
   rect(x, y, w, h) { this.moveTo(x, y); this.lineTo(x + w, y); this.lineTo(x + w, y + h); this.lineTo(x, y + h); this.closePath(); }
   roundRect(x, y, w, h, r = 0) {
      r = Math.min(Array.isArray(r) ? (r[0] ?? 0) : +r, Math.abs(w) / 2, Math.abs(h) / 2);
      if (!r) return this.rect(x, y, w, h);
      this.moveTo(x + r, y);
      this.arc(x + w - r, y + r, r, -Math.PI / 2, 0);
      this.arc(x + w - r, y + h - r, r, 0, Math.PI / 2);
      this.arc(x + r, y + h - r, r, Math.PI / 2, Math.PI);
      this.arc(x + r, y + r, r, Math.PI, Math.PI * 1.5);
      this.closePath();
   }
   _flat(path) {
      const polys = path.filter((p) => p.length >= 6);
      const counts = new Int32Array(polys.map((p) => p.length / 2));
      const pts = new Float32Array(counts.reduce((s, c) => s + c * 2, 0));
      let o = 0;
      for (const p of polys) { pts.set(p, o); o += p.length; }
      return [pts, counts];
   }
   fill(a, b) {
      const path = a instanceof Path2D ? a._toDevice(this) : this._path;
      const rule = typeof a === 'string' ? a : b;
      const [pts, counts] = this._flat(path);
      if (!counts.length) return;
      N.surfaceFillPath(this._s, pts, counts, this._st.m, encodePaint(this._st.fillStyle), this._st.globalAlpha, this._comp(), this._shadow(), rule === 'evenodd');
   }
   stroke(p2d) {
      const path = p2d instanceof Path2D ? p2d._toDevice(this) : this._path;
      const hw = this._st.lineWidth * this._scale() / 2;
      const polys = [];
      for (const p of path) {
         if (p.virtual && p.length <= 2) continue;
         const n = p.length / 2;
         const segs = p.closed ? n : n - 1;
         for (let i = 0; i < segs; i++) {
            const x0 = p[i * 2], y0 = p[i * 2 + 1], x1 = p[((i + 1) % n) * 2], y1 = p[((i + 1) % n) * 2 + 1];
            const dx = x1 - x0, dy = y1 - y0, l = Math.hypot(dx, dy);
            if (!l) continue;
            const nx = -dy / l * hw, ny = dx / l * hw;
            polys.push([x0 + nx, y0 + ny, x1 + nx, y1 + ny, x1 - nx, y1 - ny, x0 - nx, y0 - ny]);
         }
         for (let i = p.closed ? 0 : 1; i < (p.closed ? n : n - 1); i++) {
            const cx = p[i * 2], cy = p[i * 2 + 1], c = [];
            const k = Math.max(8, Math.min(32, Math.ceil(hw)));
            for (let j = 0; j < k; j++) { const a = j / k * Math.PI * 2; c.push(cx + Math.cos(a) * hw, cy + Math.sin(a) * hw); }
            polys.push(c);
         }
      }
      const [pts, counts] = this._flat(polys);
      if (!counts.length) return;
      N.surfaceFillPath(this._s, pts, counts, this._st.m, encodePaint(this._st.strokeStyle), this._st.globalAlpha, this._comp(), this._shadow(), false);
   }
   clip() {}
   isPointInPath() { return false; }
   isPointInStroke() { return false; }
   createLinearGradient(x0, y0, x1, y1) { return new CanvasGradient('linear', [x0, y0, x1, y1]); }
   createRadialGradient(x0, y0, r0, x1, y1, r1) { return new CanvasGradient('radial', [x0, y0, r0, x1, y1, r1]); }
   createConicGradient(a, x, y) { return new CanvasGradient('linear', [x, y, x + 1, y]); }
   createPattern(image, rep) { return new CanvasPattern(image, rep); }
   _text(text, x, y, stroke) {
      const st = this._st;
      const f = parseFont(st.font);
      const ls = parseFloat(st.letterSpacing) || 0;
      text = String(text);
      let ox = 0;
      const align = st.textAlign === 'start' ? 'left' : st.textAlign === 'end' ? 'right' : st.textAlign;
      if (align !== 'left') {
         const w = N.fontMeasure(f.id, f.size, text, ls)[0];
         ox = align === 'center' ? -w / 2 : -w;
      }
      const oy = baselineShift(f, st.textBaseline);
      const px = x + ox, py = y + oy;
      const m = f.skew ? multiply(st.m, 1, 0, -f.skew, 1, f.skew * py, 0) : st.m;
      N.surfaceText(this._s, text, px, py, f.id, f.size, m, encodePaint(stroke ? st.strokeStyle : st.fillStyle), st.globalAlpha, this._comp(), this._shadow(), stroke ? st.lineWidth : 0, ls, f.embolden);
   }
   fillText(t, x, y) { this._text(t, x, y, false); }
   strokeText(t, x, y) { this._text(t, x, y, true); }
   measureText(text) {
      const st = this._st;
      const f = parseFont(st.font);
      const ls = parseFloat(st.letterSpacing) || 0;
      const r = N.fontMeasure(f.id, f.size, String(text), ls);
      const align = st.textAlign === 'start' ? 'left' : st.textAlign === 'end' ? 'right' : st.textAlign;
      const ox = align === 'center' ? -r[0] / 2 : align === 'right' ? -r[0] : 0;
      const shift = baselineShift(f, st.textBaseline);
      const m = new TextMetrics();
      m.width = r[0];
      m.actualBoundingBoxLeft = -(ox + r[1]);
      m.actualBoundingBoxRight = ox + r[2];
      m.actualBoundingBoxAscent = r[3] - shift;
      m.actualBoundingBoxDescent = r[4] + shift;
      m.fontBoundingBoxAscent = f.ascent - shift;
      m.fontBoundingBoxDescent = f.descent + shift;
      m.emHeightAscent = m.fontBoundingBoxAscent;
      m.emHeightDescent = m.fontBoundingBoxDescent;
      m.alphabeticBaseline = shift;
      m.hangingBaseline = shift - f.ascent * 0.8;
      m.ideographicBaseline = shift + f.descent;
      return m;
   }
   drawImage(img, ...a) {
      let sx = 0, sy = 0, sw, sh, dx, dy, dw, dh;
      const iw = img.naturalWidth || img.videoWidth || img.width, ih = img.naturalHeight || img.videoHeight || img.height;
      if (a.length === 2) { [dx, dy] = a; sw = dw = iw; sh = dh = ih; }
      else if (a.length === 4) { [dx, dy, dw, dh] = a; sw = iw; sh = ih; }
      else [sx, sy, sw, sh, dx, dy, dw, dh] = a;
      if (!iw || !ih || !dw || !dh) return;
      const st = this._st;
      if (img instanceof HTMLCanvasElement && img._kind === '2d') {
         N.surfaceDrawImage(this._s, img._ctx._s, null, iw, ih, sx, sy, sw, sh, dx, dy, dw, dh, st.m, st.globalAlpha, this._comp(), st.imageSmoothingEnabled);
         return;
      }
      const p = img.__pixels ?? (img instanceof ImageData ? img.data.buffer : null);
      if (!p) return;
      N.surfaceDrawImage(this._s, null, p, iw, ih, sx, sy, sw, sh, dx, dy, dw, dh, st.m, st.globalAlpha, this._comp(), st.imageSmoothingEnabled);
   }
   getImageData(x, y, w, h) { return new ImageData(new Uint8ClampedArray(N.surfaceGetImageData(this._s, x | 0, y | 0, w | 0, h | 0)), w | 0, h | 0); }
   putImageData(img, x, y) { N.surfacePutImageData(this._s, img.data.buffer, img.width, img.height, x | 0, y | 0); }
   createImageData(w, h) { return typeof w === 'object' ? new ImageData(w.width, w.height) : new ImageData(w, h); }
}
for (const k of ['fillStyle', 'strokeStyle', 'lineWidth', 'lineJoin', 'lineCap', 'miterLimit', 'textAlign', 'textBaseline', 'direction', 'globalAlpha',
   'globalCompositeOperation', 'shadowColor', 'shadowBlur', 'shadowOffsetX', 'shadowOffsetY', 'letterSpacing', 'wordSpacing', 'imageSmoothingEnabled',
   'imageSmoothingQuality', 'filter', 'fontKerning', 'textRendering', 'lineDashOffset', 'font']) {
   Object.defineProperty(CanvasRenderingContext2D.prototype, k, {
      get() { return this._st[k]; },
      set(v) {
         if (k === 'globalAlpha') { v = +v; if (!(v >= 0 && v <= 1)) return; }
         if ((k === 'fillStyle' || k === 'strokeStyle') && typeof v === 'string' && !parseColor(v)) return;
         this._st[k] = v;
      },
      configurable: true,
   });
}
G.CanvasRenderingContext2D = CanvasRenderingContext2D;
G.OffscreenCanvasRenderingContext2D = CanvasRenderingContext2D;
G.TextMetrics = TextMetrics;

class Path2D {
   constructor(src) { this._ops = src instanceof Path2D ? src._ops.slice() : []; }
   _toDevice(ctx) {
      const saved = [ctx._path, ctx._cur];
      ctx.beginPath();
      for (const [op, args] of this._ops) ctx[op](...args);
      const p = ctx._path;
      [ctx._path, ctx._cur] = saved;
      return p;
   }
   addPath(p) { this._ops.push(...p._ops); }
}
for (const op of ['moveTo', 'lineTo', 'closePath', 'quadraticCurveTo', 'bezierCurveTo', 'arc', 'arcTo', 'ellipse', 'rect', 'roundRect'])
   Path2D.prototype[op] = function (...args) { this._ops.push([op, args]); };
G.Path2D = Path2D;

const GPUBufferUsage = { MAP_READ: 1, MAP_WRITE: 2, COPY_SRC: 4, COPY_DST: 8, INDEX: 16, VERTEX: 32, UNIFORM: 64, STORAGE: 128, INDIRECT: 256, QUERY_RESOLVE: 512 };
const GPUTextureUsage = { COPY_SRC: 1, COPY_DST: 2, TEXTURE_BINDING: 4, STORAGE_BINDING: 8, RENDER_ATTACHMENT: 16 };
Object.assign(G, {
   GPUBufferUsage, GPUTextureUsage,
   GPUShaderStage: { VERTEX: 1, FRAGMENT: 2, COMPUTE: 4 },
   GPUMapMode: { READ: 1, WRITE: 2 },
   GPUColorWrite: { RED: 1, GREEN: 2, BLUE: 4, ALPHA: 8, ALL: 15 },
});

class GPUError { constructor(message) { this.message = message; } }
class GPUValidationError extends GPUError {}
class GPUOutOfMemoryError extends GPUError {}
class GPUInternalError extends GPUError {}
Object.assign(G, { GPUError, GPUValidationError, GPUOutOfMemoryError, GPUInternalError });
for (const name of ['GPURenderBundleEncoder', 'GPURenderBundle', 'GPUExternalTexture', 'GPUSupportedLimits', 'GPUSupportedFeatures', 'GPUAdapterInfo', 'GPUDeviceLostInfo', 'GPUCompilationInfo', 'GPUCompilationMessage', 'GPUPipelineError', 'GPUUncapturedErrorEvent'])
   if (!(name in G)) G[name] = class {};

const screens = [];
const screenCanvases = new Map();
class GPUCanvasContext {
   constructor(canvas) { this.canvas = canvas; this._config = null; this._tex = null; this._dirty = false; }
   configure(cfg) {
      this._config = { alphaMode: 'opaque', usage: GPUTextureUsage.RENDER_ATTACHMENT, ...cfg };
      this._tex?.destroy();
      this._tex = null;
      if (!screens.includes(this.canvas)) screens.push(this.canvas);
   }
   unconfigure() { this._config = null; this._tex?.destroy(); this._tex = null; }
   getConfiguration() { return this._config; }
   getCurrentTexture() {
      const c = this._config;
      if (!c) throw new DOMException('GPUCanvasContext is not configured', 'InvalidStateError');
      const w = Math.max(1, this.canvas.width | 0), h = Math.max(1, this.canvas.height | 0);
      if (!this._tex || this._tex.width !== w || this._tex.height !== h) {
         this._tex?.destroy();
         this._tex = c.device.createTexture({
            label: 'canvas', size: [w, h], format: c.format, viewFormats: c.viewFormats ?? [],
            usage: c.usage | GPUTextureUsage.RENDER_ATTACHMENT | GPUTextureUsage.COPY_SRC,
         });
      }
      this._dirty = true;
      return this._tex;
   }
}
G.GPUCanvasContext = GPUCanvasContext;

class HTMLCanvasElement extends HTMLElement {
   constructor(w = 300, h = 150) { super('canvas'); this._w = w | 0; this._h = h | 0; this._ctx = null; this._kind = null; }
   get width() { return this._w; }
   set width(v) { v = Math.max(0, v | 0); if (v !== this._w) { this._w = v; this._resized(); } }
   get height() { return this._h; }
   set height(v) { v = Math.max(0, v | 0); if (v !== this._h) { this._h = v; this._resized(); } }
   _resized() { if (this._kind === '2d') this._ctx._resize(this._w, this._h); }
   getContext(kind, opts) {
      if (this._kind && this._kind !== kind) return null;
      if (kind === '2d') this._ctx ??= new CanvasRenderingContext2D(this, opts);
      else if (kind === 'webgpu') this._ctx ??= new GPUCanvasContext(this);
      else return null;
      this._kind = kind;
      return this._ctx;
   }
   toDataURL() { return 'data:,'; }
   toBlob(cb) { setTimeout(() => cb(null), 0); }
   transferToImageBitmap() {
      const d = this._kind === '2d' ? N.surfaceGetImageData(this._ctx._s, 0, 0, this._w, this._h) : new ArrayBuffer(this._w * this._h * 4);
      return new ImageBitmap(this._w, this._h, d);
   }
   async convertToBlob() { return new Blob([]); }
   captureStream() { return null; }
}
class OffscreenCanvas extends HTMLCanvasElement {
   constructor(w, h) { super(w, h); }
}
G.HTMLCanvasElement = HTMLCanvasElement;
G.OffscreenCanvas = OffscreenCanvas;

const activeMedia = new Set();
class HTMLMediaElement extends HTMLElement {
   constructor(tag, src) {
      super(tag);
      Object.assign(this, { defaultMuted: false, autoplay: false, networkState: 0, preload: 'auto', playbackRate: 1, defaultPlaybackRate: 1,
         crossOrigin: null, playsInline: false, controls: false, _src: '', _h: null, _st: null, _paused: true, _loop: false, _volume: 1, _muted: false,
         _ready: 0, _ended: false, _errored: false, _serial: 0, _lastUpdate: 0, _vfcs: new Map(), _vfcId: 0, _frames: 0, error: null });
      if (src) this.src = src;
   }
   get src() { return this._src; }
   set src(v) {
      this._close();
      this._src = String(v ?? '');
      if (this._src && this.preload !== 'none') this._open();
   }
   get currentSrc() { return this._src; }
   _close() {
      if (this._h) N.mediaClose(this._h);
      this._h = null;
      this._st = null;
      this._ready = 0;
      this._ended = false;
      this._errored = false;
      this._paused = true;
      activeMedia.delete(this);
   }
   _open() {
      this._close();
      let path = null;
      try {
         const u = new URL(this._src, document.baseURI);
         if (u._scheme === 'jsrt') path = decodeURIComponent(u.pathname).replace(/^\/+/, '');
      } catch {}
      this._h = path ? N.mediaOpen(path) : null;
      this.networkState = 2;
      this.dispatchEvent(new Event('loadstart'));
      if (!this._h) {
         this._fail();
         return;
      }
      this._apply();
      activeMedia.add(this);
   }
   _fail() {
      this._errored = true;
      this.error = { code: 4, message: 'MEDIA_ERR_SRC_NOT_SUPPORTED' };
      setTimeout(() => this.dispatchEvent(new Event('error')), 0);
   }
   _apply() { if (this._h) N.mediaSet(this._h, this._loop, this._volume, this._muted); }
   _state() { if (this._h && !this._st) this._st = N.mediaState(this._h); return this._st; }
   load() { if (this._src) this._open(); }
   play() {
      if (!this._h && this._src) this._open();
      if (!this._h) return Promise.reject(new DOMException('No supported source', 'NotSupportedError'));
      N.mediaPlay(this._h);
      this._st = null;
      if (this._paused) {
         this._paused = false;
         this._ended = false;
         this.dispatchEvent(new Event('play'));
         if (this._ready >= 3) this.dispatchEvent(new Event('playing'));
      }
      return Promise.resolve();
   }
   pause() {
      if (this._h) N.mediaPause(this._h);
      this._st = null;
      if (!this._paused) {
         this._paused = true;
         this.dispatchEvent(new Event('pause'));
      }
   }
   get paused() { return this._paused; }
   get ended() { return this._ended; }
   get readyState() { return this._ready; }
   get duration() { const s = this._state(); return s && s[0] ? (s[1] || Infinity) : NaN; }
   get currentTime() { const s = this._state(); return s ? s[2] : 0; }
   set currentTime(t) {
      if (!this._h) return;
      N.mediaSeek(this._h, +t || 0);
      this._st = null;
      this.dispatchEvent(new Event('seeking'));
      setTimeout(() => this.dispatchEvent(new Event('seeked')), 0);
   }
   fastSeek(t) { this.currentTime = t; }
   get loop() { return this._loop; }
   set loop(v) { this._loop = !!v; this._apply(); }
   get volume() { return this._volume; }
   set volume(v) { this._volume = Math.max(0, Math.min(1, +v)); this._apply(); this.dispatchEvent(new Event('volumechange')); }
   get muted() { return this._muted; }
   set muted(v) { this._muted = !!v; this._apply(); }
   get videoWidth() { const s = this._state(); return s ? s[6] : 0; }
   get videoHeight() { const s = this._state(); return s ? s[7] : 0; }
   get buffered() { return { length: 0, start: () => 0, end: () => 0 }; }
   get seekable() { const d = this.duration; return { length: 1, start: () => 0, end: () => (isFinite(d) ? d : 0) }; }
   canPlayType(t) { return /^(video|audio)\//.test(t) ? 'maybe' : ''; }
   addTextTrack() { return {}; }
   requestVideoFrameCallback(cb) { const id = ++this._vfcId; this._vfcs.set(id, cb); return id; }
   cancelVideoFrameCallback(id) { this._vfcs.delete(id); }
   _poll(now) {
      if (!this._h) return;
      this._st = null;
      const s = this._state();
      if (s[5] && !this._errored) { this._fail(); return; }
      if (s[0] && this._ready < 1) {
         this._ready = 1;
         this.dispatchEvent(new Event('durationchange'));
         this.dispatchEvent(new Event('loadedmetadata'));
      }
      if (s[0] && this._ready < 4 && (s[8] > 0 || !s[6])) {
         this._ready = 4;
         this.networkState = 1;
         this.dispatchEvent(new Event('loadeddata'));
         this.dispatchEvent(new Event('canplay'));
         this.dispatchEvent(new Event('canplaythrough'));
         if (!this._paused) this.dispatchEvent(new Event('playing'));
         if (this.autoplay && this._paused) this.play();
      }
      if (s[8] !== this._serial) {
         this._serial = s[8];
         this._frames++;
         if (this._vfcs.size) {
            const cbs = [...this._vfcs.values()];
            this._vfcs.clear();
            const meta = { mediaTime: s[2], presentationTime: now, expectedDisplayTime: now, width: s[6], height: s[7], presentedFrames: this._frames, processingDuration: 0 };
            for (const cb of cbs) { try { cb(now, meta); } catch (e) { reportError(e); } }
         }
      }
      if (!this._paused && s[4] && !this._ended) {
         this._ended = true;
         this._paused = true;
         this.dispatchEvent(new Event('pause'));
         this.dispatchEvent(new Event('ended'));
      }
      if (!this._paused && now - this._lastUpdate >= 250) {
         this._lastUpdate = now;
         this.dispatchEvent(new Event('timeupdate'));
      }
   }
}
Object.assign(HTMLMediaElement, { HAVE_NOTHING: 0, HAVE_METADATA: 1, HAVE_CURRENT_DATA: 2, HAVE_FUTURE_DATA: 3, HAVE_ENOUGH_DATA: 4 });
Object.assign(HTMLMediaElement.prototype, { HAVE_NOTHING: 0, HAVE_METADATA: 1, HAVE_CURRENT_DATA: 2, HAVE_FUTURE_DATA: 3, HAVE_ENOUGH_DATA: 4 });
class HTMLVideoElement extends HTMLMediaElement {
   constructor() { super('video'); this.poster = ''; }
}
class HTMLAudioElement extends HTMLMediaElement {
   constructor(src) { super('audio', src); }
}
Object.assign(G, { HTMLMediaElement, HTMLVideoElement, HTMLAudioElement, Audio: HTMLAudioElement });

class AudioParam {
   constructor(node, name, v) { this._h = node._h; this._name = name; this.defaultValue = v; this.minValue = -3.4e38; this.maxValue = 3.4e38; }
   get value() { return N.audioParam(this._h, this._name, 6); }
   set value(v) { N.audioParam(this._h, this._name, 0, +v); }
   setValueAtTime(v, t) { N.audioParam(this._h, this._name, 1, +v, +t); return this; }
   linearRampToValueAtTime(v, t) { N.audioParam(this._h, this._name, 2, +v, +t); return this; }
   exponentialRampToValueAtTime(v, t) { N.audioParam(this._h, this._name, 3, +v, +t); return this; }
   setTargetAtTime(v, t, tc) { N.audioParam(this._h, this._name, 4, +v, +t, +tc); return this; }
   setValueCurveAtTime(values, t, d) { const n = values.length; for (let i = 0; i < n; i++) this.linearRampToValueAtTime(values[i], t + d * i / Math.max(1, n - 1)); return this; }
   cancelScheduledValues(t) { N.audioParam(this._h, this._name, 5, 0, +t); return this; }
   cancelAndHoldAtTime(t) { return this.cancelScheduledValues(t); }
}
class AudioNode extends EventTarget {
   constructor(ctx, kind) {
      super();
      this.context = ctx;
      this._h = N.audioNode(kind);
      this.numberOfInputs = 1;
      this.numberOfOutputs = 1;
      this.channelCount = 2;
      this.channelCountMode = 'max';
      this.channelInterpretation = 'speakers';
   }
   connect(dest) { if (dest instanceof AudioNode) N.audioConnect(this._h, dest._h); return dest; }
   disconnect(dest) { N.audioDisconnect(this._h, dest instanceof AudioNode ? dest._h : undefined); }
}
class AudioScheduledSourceNode extends AudioNode {
   start(when = 0, offset = 0) { N.audioSet(this._h, 'start', +when, +offset); }
   stop(when = 0) {
      const t = Math.max(+when, this.context.currentTime);
      N.audioSet(this._h, 'stop', t);
      setTimeout(() => this.dispatchEvent(new Event('ended')), Math.max(0, (t - this.context.currentTime) * 1000));
   }
}
class GainNode extends AudioNode {
   constructor(ctx, opts = {}) { super(ctx, 'gain'); this.gain = new AudioParam(this, 'gain', 1); if (opts.gain !== undefined) this.gain.value = opts.gain; }
}
class OscillatorNode extends AudioScheduledSourceNode {
   constructor(ctx, opts = {}) {
      super(ctx, 'oscillator');
      this.frequency = new AudioParam(this, 'frequency', 440);
      this.detune = new AudioParam(this, 'detune', 0);
      this._type = 'sine';
      if (opts.type) this.type = opts.type;
      if (opts.frequency !== undefined) this.frequency.value = opts.frequency;
   }
   get type() { return this._type; }
   set type(t) { this._type = t; N.audioSet(this._h, 'type', String(t)); }
   setPeriodicWave() {}
}
class AudioBuffer {
   constructor(opts) {
      this.numberOfChannels = opts.numberOfChannels ?? 2;
      this.length = opts.length;
      this.sampleRate = opts.sampleRate ?? 48000;
      this.duration = this.length / this.sampleRate;
      this._ch = Array.from({ length: this.numberOfChannels }, () => new Float32Array(this.length));
   }
   getChannelData(i) { return this._ch[i]; }
   copyFromChannel(dest, ch, start = 0) { dest.set(this._ch[ch].subarray(start, start + dest.length)); }
   copyToChannel(src, ch, start = 0) { this._ch[ch].set(src, start); }
}
class AudioBufferSourceNode extends AudioScheduledSourceNode {
   constructor(ctx) { super(ctx, 'buffer'); this.playbackRate = new AudioParam(this, 'playbackRate', 1); this.detune = new AudioParam(this, 'detune', 0); this._buffer = null; this._loop = false; this.loopStart = 0; this.loopEnd = 0; }
   get buffer() { return this._buffer; }
   set buffer(b) { this._buffer = b; if (b) N.audioSet(this._h, 'buffer', b._ch, b.sampleRate); }
   get loop() { return this._loop; }
   set loop(v) { this._loop = !!v; N.audioSet(this._h, 'loop', this._loop); }
}
class MediaElementAudioSourceNode extends AudioNode {
   constructor(ctx, opts) {
      super(ctx, 'media');
      this.mediaElement = opts.mediaElement;
      const el = this.mediaElement;
      const bind = () => { if (el._h) N.audioSet(this._h, 'media', el._h); };
      bind();
      el.addEventListener('loadstart', bind);
   }
}
class AnalyserNode extends AudioNode {
   constructor(ctx) { super(ctx, 'analyser'); this._fft = 2048; this._min = -100; this._max = -30; this._sm = 0.8; this._sync(); }
   _sync() { N.audioSet(this._h, 'analyser', this._fft, this._min, this._max, this._sm); }
   get fftSize() { return this._fft; }
   set fftSize(v) { this._fft = v; this._sync(); }
   get frequencyBinCount() { return this._fft / 2; }
   get minDecibels() { return this._min; }
   set minDecibels(v) { this._min = v; this._sync(); }
   get maxDecibels() { return this._max; }
   set maxDecibels(v) { this._max = v; this._sync(); }
   get smoothingTimeConstant() { return this._sm; }
   set smoothingTimeConstant(v) { this._sm = v; this._sync(); }
   getByteFrequencyData(a) { N.audioAnalyserData(this._h, 0, a); }
   getFloatFrequencyData(a) { N.audioAnalyserData(this._h, 1, a); }
   getByteTimeDomainData(a) { N.audioAnalyserData(this._h, 2, a); }
   getFloatTimeDomainData(a) { N.audioAnalyserData(this._h, 3, a); }
}
class StereoPannerNode extends AudioNode {
   constructor(ctx) { super(ctx, 'panner'); this.pan = new AudioParam(this, 'pan', 0); }
}
class DynamicsCompressorNode extends AudioNode {
   constructor(ctx) {
      super(ctx, 'compressor');
      this.threshold = new AudioParam(this, 'threshold', -24);
      this.knee = new AudioParam(this, 'knee', 30);
      this.ratio = new AudioParam(this, 'ratio', 12);
      this.attack = new AudioParam(this, 'attack', 0.003);
      this.release = new AudioParam(this, 'release', 0.25);
   }
   get reduction() { return N.audioParam(this._h, 'reduction', 6); }
}
class PassNode extends AudioNode {
   constructor(ctx, params) {
      super(ctx, 'pass');
      for (const [k, v] of Object.entries(params)) this[k] = { value: v, defaultValue: v, setValueAtTime() { return this; }, linearRampToValueAtTime() { return this; }, exponentialRampToValueAtTime() { return this; }, setTargetAtTime() { return this; }, cancelScheduledValues() { return this; } };
   }
}
class AudioDestinationNode extends AudioNode {
   constructor(ctx) { super(ctx, 'destination'); this.maxChannelCount = 2; this.numberOfOutputs = 0; }
}
class BaseAudioContext extends EventTarget {
   constructor() {
      super();
      this.state = 'running';
      this.sampleRate = N.audioRate();
      this.destination = new AudioDestinationNode(this);
      this.listener = {};
      this.baseLatency = 0.04;
      this.outputLatency = 0.04;
   }
   get currentTime() { return N.audioTime(); }
   resume() { this.state = 'running'; return Promise.resolve(); }
   suspend() { this.state = 'suspended'; return Promise.resolve(); }
   close() { this.state = 'closed'; return Promise.resolve(); }
   getOutputTimestamp() { return { contextTime: this.currentTime, performanceTime: performance.now() }; }
   createGain() { return new GainNode(this); }
   createOscillator() { return new OscillatorNode(this); }
   createBufferSource() { return new AudioBufferSourceNode(this); }
   createMediaElementSource(el) { return new MediaElementAudioSourceNode(this, { mediaElement: el }); }
   createAnalyser() { return new AnalyserNode(this); }
   createStereoPanner() { return new StereoPannerNode(this); }
   createBiquadFilter() { const n = new PassNode(this, { frequency: 350, Q: 1, gain: 0, detune: 0 }); n.type = 'lowpass'; n.getFrequencyResponse = () => {}; return n; }
   createDynamicsCompressor() { return new DynamicsCompressorNode(this); }
   createDelay() { return new PassNode(this, { delayTime: 0 }); }
   createConvolver() { return new PassNode(this, {}); }
   createWaveShaper() { return new PassNode(this, {}); }
   createChannelSplitter() { return new PassNode(this, {}); }
   createChannelMerger() { return new PassNode(this, {}); }
   createPeriodicWave() { return {}; }
   createBuffer(ch, len, rate) { return new AudioBuffer({ numberOfChannels: ch, length: len, sampleRate: rate }); }
   decodeAudioData(buf, ok, fail) {
      const p = N.audioDecode(buf).then(([l, r]) => {
         const left = new Float32Array(l), right = new Float32Array(r);
         const b = new AudioBuffer({ numberOfChannels: 2, length: left.length, sampleRate: this.sampleRate });
         b._ch = [left, right];
         ok?.(b);
         return b;
      });
      p.catch((e) => fail?.(e));
      return p;
   }
}
class AudioContext extends BaseAudioContext {}
Object.assign(G, { AudioContext, webkitAudioContext: AudioContext, OfflineAudioContext: AudioContext, BaseAudioContext, AudioNode, AnalyserNode, GainNode, OscillatorNode,
   AudioBufferSourceNode, MediaElementAudioSourceNode, StereoPannerNode, DynamicsCompressorNode, AudioBuffer, AudioParam, AudioScheduledSourceNode, AudioDestinationNode });

class FontFace {
   constructor(family, source, desc = {}) {
      this.family = String(family).replace(/^['"]|['"]$/g, '');
      this.source = source;
      this.weight = String(desc.weight ?? 'normal');
      this.style = String(desc.style ?? 'normal');
      this.display = desc.display ?? 'auto';
      this.status = 'unloaded';
      this.loaded = new Promise((res, rej) => { this._res = res; this._rej = rej; });
      this.loaded.catch(() => {});
   }
   async load() {
      if (this.status === 'loaded') return this;
      this.status = 'loading';
      try {
         let bytes;
         if (typeof this.source === 'string') {
            const m = /url\(\s*(['"]?)(.*?)\1\s*\)/.exec(this.source);
            const r = fetchSync(m ? m[2] : this.source);
            if (!r.ok) throw new DOMException('Font not found: ' + this.source, 'NetworkError');
            bytes = r._bytes;
         } else {
            bytes = toBytes(this.source);
         }
         const w = this.weight === 'bold' ? 700 : this.weight === 'normal' ? 400 : parseInt(this.weight) || 400;
         if (!N.fontLoad(this.family, bytes, w, this.style === 'italic' || this.style === 'oblique')) throw new DOMException('Invalid font data for ' + this.family, 'SyntaxError');
         fontsChanged();
         this.status = 'loaded';
         this._res(this);
         return this;
      } catch (e) {
         this.status = 'error';
         this._rej(e);
         throw e;
      }
   }
}
class FontFaceSet extends EventTarget {
   constructor() { super(); this._f = new Set(); this.status = 'loaded'; this.ready = Promise.resolve(this); }
   add(f) { this._f.add(f); if (f.status === 'unloaded') f.load().catch(() => {}); return this; }
   delete(f) { return this._f.delete(f); }
   has(f) { return this._f.has(f); }
   clear() { this._f.clear(); }
   check() { return true; }
   load() { return Promise.resolve([...this._f]); }
   forEach(fn) { this._f.forEach((f) => fn(f, f, this)); }
   get size() { return this._f.size; }
   values() { return this._f.values(); }
   [Symbol.iterator]() { return this._f.values(); }
}
G.FontFace = FontFace;
G.FontFaceSet = FontFaceSet;

class Document extends Node {
   constructor() {
      super();
      this.nodeType = 9;
      this.documentElement = new HTMLElement('html');
      this.head = new HTMLElement('head');
      this.body = new HTMLElement('body');
      this.documentElement.appendChild(this.head);
      this.documentElement.appendChild(this.body);
      this.fonts = new FontFaceSet();
      this.readyState = 'complete';
      this.visibilityState = 'visible';
      this.hidden = false;
      this.title = '';
      this.cookie = '';
      this.baseURI = BASE + 'index.html';
      this.URL = this.baseURI;
      this.characterSet = 'UTF-8';
      this.activeElement = this.body;
   }
   get location() { return G.location; }
   createElement(tag) {
      switch (String(tag).toLowerCase()) {
         case 'canvas': return new HTMLCanvasElement();
         case 'img': return new HTMLImageElement();
         case 'video': return new HTMLVideoElement();
         case 'audio': return new HTMLAudioElement();
         default: return new HTMLElement(tag);
      }
   }
   createElementNS(ns, tag) { return this.createElement(tag); }
   createTextNode(t) { const n = new Node(); n.nodeType = 3; n.textContent = t; return n; }
   createDocumentFragment() { return new HTMLElement('fragment'); }
   createEvent() { return new Event(''); }
   getElementById(id) { return querySelect(this.documentElement, '#' + id, true)[0] ?? null; }
   querySelector(s) { return this.documentElement.querySelector(s); }
   querySelectorAll(s) { return this.documentElement.querySelectorAll(s); }
   getElementsByTagName(t) { return t.toLowerCase() === 'html' ? [this.documentElement] : this.documentElement.getElementsByTagName(t); }
   getElementsByClassName(c) { return this.documentElement.getElementsByClassName(c); }
   hasFocus() { return true; }
   exitFullscreen() { return Promise.resolve(); }
}
const document = new Document();
G.Document = Document;
G.document = document;
G.location = Object.assign(new URL(document.baseURI), { assign() {}, replace() {}, reload() {} });
G.history = { length: 1, state: null, pushState() {}, replaceState() {}, back() {}, forward() {}, go() {} };
G.navigator = {
   userAgent: 'Mozilla/5.0 (jsrt) AppleWebKit/537.36 (KHTML, like Gecko) jsrt/0.1',
   appVersion: '5.0 (jsrt)', platform: 'jsrt', vendor: '', language: 'en-US', languages: ['en-US', 'en'],
   hardwareConcurrency: 4, maxTouchPoints: 0, onLine: true, cookieEnabled: false, webdriver: false,
   gpu: N.gpu, getGamepads: () => [], vibrate: () => false,
   mediaDevices: { getUserMedia: () => Promise.reject(new DOMException('not supported', 'NotSupportedError')) },
};
G.devicePixelRatio = 1;
G.innerWidth = G.outerWidth = N.width;
G.innerHeight = G.outerHeight = N.height;
G.screen = { width: N.width, height: N.height, availWidth: N.width, availHeight: N.height, colorDepth: 24, pixelDepth: 24, orientation: { type: 'landscape-primary', angle: 0, addEventListener() {} } };
G.scrollX = G.scrollY = G.pageXOffset = G.pageYOffset = 0;
G.matchMedia = (q) => ({ matches: false, media: q, onchange: null, addEventListener() {}, removeEventListener() {}, addListener() {}, removeListener() {} });
G.getComputedStyle = () => ({ getPropertyValue: () => '' });
G.scrollTo = G.scroll = G.focus = G.blur = G.print = () => {};
G.alert = (m) => N.log(2, 'alert: ' + m);
G.confirm = () => false;
G.prompt = () => null;
G.open = () => null;
G.close = () => {};
G.isSecureContext = true;
G.origin = G.location.origin;
G.name = '';
G.frames = G;
G.parent = G;
G.top = G;
G.opener = null;
G.frameElement = null;

const observer = () => class { observe() {} unobserve() {} disconnect() {} takeRecords() { return []; } };
G.ResizeObserver = observer();
G.MutationObserver = observer();
G.IntersectionObserver = observer();
G.PerformanceObserver = observer();
class AbortSignal extends EventTarget {
   constructor() { super(); this.aborted = false; this.reason = undefined; }
   throwIfAborted() { if (this.aborted) throw this.reason; }
   static timeout() { return new AbortSignal(); }
   static abort(r) { const s = new AbortSignal(); s.aborted = true; s.reason = r; return s; }
}
class AbortController {
   constructor() { this.signal = new AbortSignal(); }
   abort(r) { if (this.signal.aborted) return; this.signal.aborted = true; this.signal.reason = r; this.signal.dispatchEvent(new Event('abort')); }
}
G.AbortController = AbortController;
G.AbortSignal = AbortSignal;
class Worker extends EventTarget {
   constructor() { super(); setTimeout(() => this.dispatchEvent(new MessageEvent('message', { data: false })), 0); }
   postMessage() {}
   terminate() {}
}
G.Worker = Worker;
class DOMParser {
   parseFromString() { return new Document(); }
}
G.DOMParser = DOMParser;
class DOMMatrix {
   constructor(m) { [this.a, this.b, this.c, this.d, this.e, this.f] = m ?? [1, 0, 0, 1, 0, 0]; }
}
G.DOMMatrix = DOMMatrix;
G.WebGLRenderingContext = class {};
G.WebGL2RenderingContext = class {};


const COMPOSITE_WGSL = `
struct L { rect: vec4f, uv: vec4f, opacity: vec4f };
@group(0) @binding(0) var<uniform> l: L;
@group(0) @binding(1) var tex: texture_2d<f32>;
@group(0) @binding(2) var samp: sampler;
struct V { @builtin(position) pos: vec4f, @location(0) uv: vec2f };
@vertex fn vs(@builtin(vertex_index) i: u32) -> V {
  let c = vec2f(f32(i & 1u), f32(i >> 1u));
  var o: V;
  let p = l.rect.xy + c * l.rect.zw;
  o.pos = vec4f(p.x * 2.0 - 1.0, 1.0 - p.y * 2.0, 0.0, 1.0);
  o.uv = l.uv.xy + c * l.uv.zw;
  return o;
}
@fragment fn fs(in: V) -> @location(0) vec4f { return textureSample(tex, samp, in.uv) * l.opacity.x; }
`;
const layerOpacity = (el) => {
   const target = el.style.display === 'none' || el.style.visibility === 'hidden' ? 0 : Math.max(0, Math.min(1, parseFloat(el.style.opacity ?? '1')));
   const m = /opacity\s+([\d.]+)(ms|s)/.exec(el.style.transition ?? '');
   const dur = m ? parseFloat(m[1]) * (m[2] === 'ms' ? 1 : 1000) : 0;
   const st = el.__fade ??= { value: target, from: target, to: target, start: frameNow };
   if (st.to !== target) { st.from = st.value; st.to = target; st.start = frameNow; }
   const k = dur > 0 ? Math.min(1, (frameNow - st.start) / dur) : 1;
   st.value = st.from + (st.to - st.from) * (k * (2 - k));
   return st.value;
};
let compositor = null;
const composite = (ctx) => {
   const videos = document.getElementsByTagName('video').filter((v) => v._h && v._serial > 0);
   const layers = videos.map((v) => [v, layerOpacity(v)]).filter(([, o]) => o > 0.002);
   if (!layers.length) return null;
   const device = ctx._config.device;
   const W = ctx._tex.width, H = ctx._tex.height, format = ctx._tex.format;
   if (!compositor || compositor.device !== device || compositor.format !== format) {
      const module = device.createShaderModule({ code: COMPOSITE_WGSL });
      const blend = { color: { srcFactor: 'one', dstFactor: 'one-minus-src-alpha' }, alpha: { srcFactor: 'one', dstFactor: 'one-minus-src-alpha' } };
      compositor = {
         device, format, layers: new Map(),
         pipe: device.createRenderPipeline({ layout: 'auto', primitive: { topology: 'triangle-strip' }, vertex: { module, entryPoint: 'vs' }, fragment: { module, entryPoint: 'fs', targets: [{ format, blend }] } }),
         sampler: device.createSampler({ magFilter: 'linear', minFilter: 'linear' }),
      };
   }
   const c = compositor;
   if (!c.out || c.out.width !== W || c.out.height !== H) {
      c.out?.destroy();
      c.out = device.createTexture({ size: [W, H], format, usage: GPUTextureUsage.RENDER_ATTACHMENT | GPUTextureUsage.COPY_SRC });
      c.canvasGroup = null;
   }
   const draws = [];
   const quad = (tex, rect, uv, opacity, key) => {
      let e = c.layers.get(key);
      if (!e || e.tex !== tex) {
         const ubo = e?.ubo ?? device.createBuffer({ size: 48, usage: GPUBufferUsage.UNIFORM | GPUBufferUsage.COPY_DST });
         e = { tex, ubo, group: device.createBindGroup({ layout: c.pipe.getBindGroupLayout(0), entries: [{ binding: 0, resource: { buffer: ubo } }, { binding: 1, resource: tex.createView() }, { binding: 2, resource: c.sampler }] }) };
         c.layers.set(key, e);
      }
      device.queue.writeBuffer(e.ubo, 0, new Float32Array([...rect, ...uv, opacity, 0, 0, 0]));
      draws.push(e.group);
   };
   for (const [v, opacity] of layers) {
      const vw = v.videoWidth, vh = v.videoHeight;
      if (!vw || !vh) continue;
      let vt = v.__tex;
      if (!vt || vt.width !== vw || vt.height !== vh || vt.__device !== device) {
         vt = v.__tex = device.createTexture({ size: [vw, vh], format: 'rgba8unorm', usage: GPUTextureUsage.TEXTURE_BINDING | GPUTextureUsage.COPY_DST | GPUTextureUsage.RENDER_ATTACHMENT });
         vt.__device = device;
         v.__uploaded = -1;
      }
      if (v.__uploaded !== v._serial) {
         device.queue.copyExternalImageToTexture({ source: v }, { texture: vt }, [vw, vh]);
         v.__uploaded = v._serial;
      }
      const fit = v.style.objectFit || 'contain';
      let rect = [0, 0, 1, 1], uv = [0, 0, 1, 1];
      const sa = vw / vh, da = W / H;
      if (fit === 'cover') {
         if (sa > da) { const k = da / sa; uv = [(1 - k) / 2, 0, k, 1]; } else { const k = sa / da; uv = [0, (1 - k) / 2, 1, k]; }
      } else if (fit === 'contain') {
         if (sa > da) { const k = da / sa; rect = [0, (1 - k) / 2, 1, k]; } else { const k = sa / da; rect = [(1 - k) / 2, 0, k, 1]; }
      }
      quad(vt, rect, uv, opacity, v);
   }
   quad(ctx._tex, [0, 0, 1, 1], [0, 0, 1, 1], 1, 'canvas');
   const enc = device.createCommandEncoder();
   const pass = enc.beginRenderPass({ colorAttachments: [{ view: c.out.createView(), loadOp: 'clear', storeOp: 'store', clearValue: [0, 0, 0, 1] }] });
   pass.setPipeline(c.pipe);
   for (const g of draws) { pass.setBindGroup(0, g); pass.draw(4); }
   pass.end();
   device.queue.submit([enc.finish()]);
   return c.out;
};

const presentCanvas = (c, name, videos) => {
   const ctx = c._ctx;
   if (!ctx) return;
   if (c._kind === '2d') {
      N.surfacePresent(ctx._s, ctx._opaque, name);
      return;
   }
   if (c._kind === 'webgpu' && ctx._tex) {
      const out = videos ? composite(ctx) : null;
      if (out) N.gpu.__present(out, true, name);
      else if (ctx._dirty) N.gpu.__present(ctx._tex, ctx._config.alphaMode !== 'premultiplied', name);
      ctx._dirty = false;
   }
};

const jsrtApi = new EventTarget();
jsrtApi.postMessage = (m) => N.postMessage(typeof m === 'string' ? m : JSON.stringify(m));
jsrtApi.screens = [];
jsrtApi.setScreen = (canvas, name = '') => {
   if (canvas) screenCanvases.set(String(name), canvas);
   else screenCanvases.delete(String(name));
};
jsrtApi.now = () => N.now();
G.jsrt = jsrtApi;

G.__jsrt = {
   tick(now) { frameNow = now; },
   runTimers() {
      const due = [];
      for (const [id, t] of timers) if (t.at <= frameNow) due.push([id, t]);
      due.sort((x, y) => x[1].at - y[1].at || x[0] - y[0]);
      for (const [id, t] of due) {
         if (!timers.has(id)) continue;
         if (t.repeat) t.at = Math.max(t.at + Math.max(t.ms, 1), frameNow + 1);
         else timers.delete(id);
         try {
            if (typeof t.fn === 'function') t.fn(...t.args);
            else (0, eval)(String(t.fn));
         } catch (e) { reportError(e); }
      }
      return due.length;
   },
   frame() {
      for (const el of activeMedia) el._poll(frameNow);
      const cbs = rafs;
      rafs = new Map();
      for (const fn of cbs.values()) {
         try { fn(frameNow); } catch (e) { reportError(e); }
      }
   },
   present() {
      if (screenCanvases.size) {
         let first = true;
         for (const [name, c] of screenCanvases) {
            presentCanvas(c, name, first);
            first = false;
         }
         return;
      }
      const c = screens.find((s) => s._ctx?._config);
      if (c) presentCanvas(c, '', true);
   },
   screens(list) {
      jsrtApi.screens = list;
      jsrtApi.dispatchEvent(new Event('screens'));
   },
   message(data) { jsrtApi.dispatchEvent(new MessageEvent('message', { data })); },
   resize(w, h) {
      G.innerWidth = G.outerWidth = w;
      G.innerHeight = G.outerHeight = h;
      G.screen.width = G.screen.availWidth = w;
      G.screen.height = G.screen.availHeight = h;
      G.dispatchEvent(new Event('resize'));
   },
   key(type, key, code) {
      const ev = new KeyboardEvent(type, { key, code, bubbles: true, cancelable: true });
      document.dispatchEvent(ev);
      if (!ev._stop) G.dispatchEvent(ev);
   },
};
})();
