const decodeValue = (raw) => {
   const i = raw.indexOf(':');
   if (i > -1) {
      const type = raw.slice(0, i), val = raw.slice(i + 1);
      switch (type) {
         case 'int': return parseInt(val, 10);
         case 'float': return parseFloat(val);
         case 'bool': return val.toLowerCase() === 'true';
         case 'NoneType': return null;
      }
   }
   return raw;
};

const decode = (s) => decodeURIComponent(s.replace(/\+/g, ' '));

export function parseBcp(line) {
   const q = line.indexOf('?');
   if (q === -1) return { command: line.trim().toLowerCase(), params: {} };
   const command = line.slice(0, q).toLowerCase();
   const query = line.slice(q + 1);
   if (query.startsWith('json=')) {
      try { return { command, params: JSON.parse(query.slice(5)) }; } catch {}
   }
   const params = {};
   for (const pair of query.split('&')) {
      if (!pair) continue;
      const eq = pair.indexOf('=');
      params[decode(eq === -1 ? pair : pair.slice(0, eq))] = decodeValue(eq === -1 ? '' : decode(pair.slice(eq + 1)));
   }
   if (typeof params.json === 'string') {
      try { Object.assign(params, JSON.parse(params.json)); delete params.json; } catch {}
   }
   return { command, params };
}

const encodeValue = (v) => {
   if (v === null || v === undefined) return 'NoneType:';
   if (typeof v === 'boolean') return `bool:${v ? 'True' : 'False'}`;
   if (typeof v === 'number') return Number.isInteger(v) ? `int:${v}` : `float:${v}`;
   return String(v);
};

export function encodeBcp(command, params = {}) {
   const entries = Object.entries(params).filter(([, v]) => v !== undefined);
   if (entries.some(([, v]) => typeof v === 'object' && v !== null)) return `${command}?json=${JSON.stringify(params)}`;
   const parts = entries.map(([k, v]) => `${encodeURIComponent(k)}=${encodeURIComponent(encodeValue(v))}`);
   return parts.length ? `${command}?${parts.join('&')}` : command;
}

const COMMANDS = new Set(['hello', 'reset', 'goodbye', 'connect', 'ball_start', 'ball_end', 'mode_start', 'mode_stop', 'mode_list', 'player_added', 'player_turn_start', 'player_variable', 'machine_variable', 'switch', 'device', 'trigger', 'settings', 'slides_play', 'slides_clear', 'sounds_play', 'widgets_play']);

const listeners = new Map();
const wanted = new Set();
let pending = [];
let options = { name: 'JS Media', version: '1.0' };
let connected = false;

const emit = (event, params) => {
   for (const fn of [...(listeners.get(event) ?? [])]) {
      try { fn(params); } catch (err) { console.error(err); }
   }
};

const greet = (who) => {
   connected = true;
   bcp.send('hello', { version: '1.1', controller_name: options.name, controller_version: options.version });
   for (const category of ['player_vars', 'machine_vars', 'core_events']) bcp.send('monitor_start', { category });
   for (const event of wanted) bcp.send('register_trigger', { event });
   emit('connect', { controller_name: who });
};

const receive = (data) => {
   if (data === 'connect') return greet('VPX table');
   if (!data.startsWith('bcp:')) return;
   const { command, params } = parseBcp(data.slice(4));
   if (command === 'hello') return greet(params.controller_name || 'connected');
   if (command === 'reset') {
      bcp.send('reset_complete');
      if (!connected) emit('connect', { controller_name: 'connected' });
      connected = true;
   }
   if (command === 'player_added' || command === 'player_turn_start') {
      bcp.players[params.player_num] ??= {};
      bcp.player = bcp.players[params.player_num];
   }
   if (command === 'player_variable') (bcp.players[params.player_num] ??= bcp.player)[params.name] = params.value;
   if (command === 'machine_variable') bcp.machine[params.name] = params.value;
   emit(command, params);
   if (command === 'trigger' && params.name) emit(params.name, params);
};

jsrt.addEventListener('message', (e) => (pending ? pending.push(String(e.data)) : receive(String(e.data))));

export const bcp = {
   player: {},
   players: {},
   machine: {},
   on(event, fn) {
      if (!listeners.has(event)) listeners.set(event, new Set());
      listeners.get(event).add(fn);
      if (!COMMANDS.has(event) && !wanted.has(event)) {
         wanted.add(event);
         if (connected) bcp.send('register_trigger', { event });
      }
      return () => bcp.off(event, fn);
   },
   off(event, fn) {
      listeners.get(event)?.delete(fn);
   },
   send(command, params) {
      jsrt.postMessage('bcp:' + encodeBcp(command, params));
   },
   trigger(name, params) {
      bcp.send('trigger', { name, ...params });
   },
   start(settings = {}) {
      options = { ...options, ...settings };
      const early = pending ?? [];
      pending = null;
      early.forEach(receive);
      return bcp;
   },
};
