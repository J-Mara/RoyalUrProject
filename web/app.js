'use strict';

// All rules and values come from the server (/api/analyze); this file only draws the
// board, rolls dice, and keeps score.

const PIECES = 7;
const ROSETTES = new Set([4, 8, 14]);
const EXIT = 15;

// Loss thresholds in percentage points of win probability.
const RATINGS = [
  [1e-7, 'Best'],
  [0.25, 'Excellent'],
  [1, 'Good'],
  [3, 'Inaccuracy'],
  [8, 'Mistake'],
  [Infinity, 'Blunder'],
];

const $ = (id) => document.getElementById(id);
const other = (p) => (p === 'you' ? 'bot' : 'you');
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));

let game = null;
let gameToken = 0;

// ---------- board geometry ----------

// Physical cell of a path square for a side. Rows: 0 = bot lane, 1 = shared, 2 = your lane.
function cellOf(side, sq) {
  const col = sq <= 4 ? 4 - sq : sq <= 12 ? sq - 5 : 20 - sq;
  const row = sq >= 5 && sq <= 12 ? 1 : side === 'you' ? 2 : 0;
  return { row, col };
}

// Inverse: what a grid cell is.
function cellInfo(row, col) {
  if (row !== 1 && (col === 4 || col === 5)) {
    return { pile: col === 4 ? 'start' : 'end', side: row === 0 ? 'bot' : 'you' };
  }
  const sq = row === 1 ? col + 5 : col <= 3 ? 4 - col : 20 - col;
  return { sq, side: row === 1 ? null : row === 0 ? 'bot' : 'you' };
}

// ---------- helpers ----------

const finished = (side) => PIECES - game.side[side].waiting - game.side[side].board.size;
const squares = (set) => (set.size ? [...set].sort((a, b) => a - b).join(',') : '-');
const parseSquares = (text) => new Set(text === '-' ? [] : text.split(',').map(Number));
const pct = (p) => (100 * p).toFixed(1) + '%';

// Provisional; calibrated with `ur calibrate` (see PROGRESS.md).
const accuracy = (avgLossPts) => 100 * Math.exp(-avgLossPts / 0.4);

function rate(lossPts) {
  for (const [limit, name] of RATINGS) if (lossPts <= limit) return name;
  return 'Blunder';
}

function describe(m) {
  const from = m.from === 0 ? 'in' : m.from;
  const to = m.to === EXIT ? 'off' : m.to;
  return `${from}→${to}${m.capture ? ' ×' : ''}${m.extra ? ' ✦' : ''}`;
}

async function analyze(mover) {
  const me = game.side[mover];
  const them = game.side[other(mover)];
  const q = new URLSearchParams({
    mine: squares(me.board), theirs: squares(them.board), mw: me.waiting, tw: them.waiting,
  });
  const r = await fetch('/api/analyze?' + q);
  if (!r.ok) throw new Error((await r.json()).error || r.statusText);
  return r.json();
}

// ---------- game flow ----------

function newGame() {
  const first = $('firstPlayer').value;
  game = {
    token: ++gameToken,
    side: {
      you: { board: new Set(), waiting: PIECES },
      bot: { board: new Set(), waiting: PIECES },
    },
    turn: first === 'random' ? (Math.random() < 0.5 ? 'you' : 'bot') : first,
    phase: 'idle',
    analysis: null,
    dice: null,
    roll: null,
    moves: [],
    hint: false,
    hover: null,
    last: null,
    history: [],
    decisions: [],
    over: false,
  };
  $('log').innerHTML = '';
  setStatus(game.turn === 'you' ? 'You go first.' : 'Bot goes first.');
  render();
  startTurn();
}

async function startTurn() {
  const token = game.token;
  game.phase = 'analyzing';
  game.roll = null;
  game.dice = null;
  game.moves = [];
  game.hint = false;
  render();
  let a;
  try {
    a = await analyze(game.turn);
  } catch (e) {
    setStatus('Server error: ' + e.message + ' (is ./build/ur serve running?)');
    return;
  }
  if (token !== game.token) return;
  game.analysis = a;
  game.history.push(game.turn === 'you' ? a.value : 1 - a.value);
  if (game.turn === 'you' && !$('autoRoll').checked) {
    game.phase = 'await-roll';
    setStatus('Your turn. Roll the dice.');
    render();
    return;
  }
  await sleep(game.turn === 'bot' ? 550 : 200);
  if (token !== game.token) return;
  doRoll();
}

function doRoll() {
  const token = game.token;
  game.dice = Array.from({ length: 4 }, () => (Math.random() < 0.5 ? 1 : 0));
  game.roll = game.dice.reduce((a, b) => a + b, 0);
  game.moves = game.analysis.rolls[game.roll].moves;
  const who = game.turn === 'you' ? 'You' : 'Bot';

  if (game.moves.length === 0) {
    game.phase = 'passing';
    setStatus(`${who} rolled ${game.roll}: ${game.roll === 0 ? 'no move' : 'no legal move'}, turn passes.`);
    addLog(game.turn, game.roll, null, null, null);
    render();
    setTimeout(() => {
      if (token !== game.token) return;
      game.turn = other(game.turn);
      startTurn();
    }, 1200);
    return;
  }
  if (game.turn === 'you') {
    game.phase = 'await-move';
    setStatus(`You rolled ${game.roll}. Choose a piece.`);
    render();
  } else {
    game.phase = 'bot-moving';
    setStatus(`Bot rolled ${game.roll}…`);
    render();
    setTimeout(() => token === game.token && botMove(), 750);
  }
}

function botChoice(moves) {
  const level = $('botLevel').value;
  if (level === 'random') return moves[Math.floor(Math.random() * moves.length)];
  const t = parseFloat(level);
  const best = Math.max(...moves.map((m) => m.value));
  if (t === 0) return moves.find((m) => m.value === best);
  // Softmax over loss in percentage points: lower temperature = stronger bot.
  const weights = moves.map((m) => Math.exp(-((best - m.value) * 100) / t));
  let r = Math.random() * weights.reduce((a, b) => a + b, 0);
  for (let i = 0; i < moves.length; i++) if ((r -= weights[i]) <= 0) return moves[i];
  return moves[moves.length - 1];
}

function botMove() {
  applyMove(botChoice(game.moves));
}

function applyMove(m) {
  const mover = game.turn;
  const best = Math.max(...game.moves.map((x) => x.value));
  const lossPts = (best - m.value) * 100;
  const forced = game.moves.length === 1;
  if (mover === 'you' && !forced) game.decisions.push(lossPts);
  addLog(mover, game.roll, m, forced ? 'Forced' : rate(lossPts), forced ? null : lossPts);

  game.side[mover] = { board: parseSquares(m.after.mine), waiting: m.after.mw };
  game.side[other(mover)] = { board: parseSquares(m.after.theirs), waiting: m.after.tw };
  game.last = { mover, from: m.from, to: m.to };
  game.moves = [];
  game.hover = null;

  if (finished(mover) === PIECES) {
    game.over = true;
    game.phase = 'over';
    game.history.push(mover === 'you' ? 1 : 0);
    const d = game.decisions;
    const avg = d.length ? d.reduce((a, b) => a + b, 0) / d.length : 0;
    setStatus(
      (mover === 'you' ? 'You win!' : 'The bot wins.') +
        (d.length ? ` Accuracy ${accuracy(avg).toFixed(1)} (avg loss ${avg.toFixed(3)} pts over ${d.length} decisions).` : '')
    );
    render();
    return;
  }
  if (!m.extra) game.turn = other(mover);
  else setStatus(`${mover === 'you' ? 'You' : 'Bot'} landed on a rosette: roll again.`);
  startTurn();
}

function onPick(from) {
  if (game.phase !== 'await-move') return;
  const m = game.moves.find((x) => x.from === from);
  if (m) applyMove(m);
}

// ---------- rendering ----------

function setStatus(text) {
  $('status').textContent = text;
}

function render() {
  if (!game) return;
  renderBoard();
  renderDice();
  renderPanel();
  $('rollBtn').disabled = game.phase !== 'await-roll';
  $('hintBtn').disabled = game.phase !== 'await-move' || game.moves.length < 2;
  const label = (s) => `waiting ${game.side[s].waiting} · finished ${finished(s)}`;
  $('botCount').textContent = label('bot');
  $('youCount').textContent = label('you');
}

function renderBoard() {
  const board = $('board');
  board.innerHTML = '';
  game.hover = null;
  const yourMoves = game.phase === 'await-move' ? game.moves : [];
  const byFrom = new Map(yourMoves.map((m) => [m.from, m]));
  const best = yourMoves.length ? Math.max(...yourMoves.map((m) => m.value)) : null;
  const showValues = $('showValues').checked;
  const hintFroms = game.hint ? new Set(yourMoves.filter((m) => m.value === best).map((m) => m.from)) : new Set();

  const lastCells = [];
  if (game.last) {
    const { mover, from, to } = game.last;
    const row = mover === 'you' ? 2 : 0;
    lastCells.push(['last-from', from === 0 ? { row, col: 4 } : cellOf(mover, from)]);
    lastCells.push(['last-to', to === EXIT ? { row, col: 5 } : cellOf(mover, to)]);
  }

  const badge = (m) => {
    const b = document.createElement('span');
    b.className = 'badge' + (m.value === best ? ' best' : '');
    b.textContent = pct(m.value);
    return b;
  };

  for (let row = 0; row < 3; row++) {
    for (let col = 0; col < 8; col++) {
      const info = cellInfo(row, col);
      const cell = document.createElement('div');
      cell.className = 'cell';
      for (const [cls, c] of lastCells) if (c.row === row && c.col === col) cell.classList.add(cls);

      if (info.pile) {
        cell.classList.add('pile');
        const s = game.side[info.side];
        const n = info.pile === 'start' ? s.waiting : finished(info.side);
        const stack = document.createElement('div');
        stack.className = 'stack';
        for (let i = 0; i < n; i++) {
          const d = document.createElement('span');
          d.className = 'mini ' + info.side;
          stack.appendChild(d);
        }
        const caption = document.createElement('div');
        caption.textContent = info.pile === 'start' ? 'start' : 'home';
        cell.append(stack, caption);
        if (info.side === 'you' && info.pile === 'start' && byFrom.has(0)) {
          cell.classList.add('clickable');
          if (hintFroms.has(0)) cell.classList.add('hint');
          cell.addEventListener('click', () => onPick(0));
          cell.addEventListener('mouseenter', () => setHover(0));
          cell.addEventListener('mouseleave', () => setHover(null));
          if (showValues) cell.appendChild(badge(byFrom.get(0)));
        }
      } else {
        if (ROSETTES.has(info.sq)) cell.classList.add('rosette');
        cell.title = `square ${info.sq}`;
        let owner = null;
        if (info.side === null) {
          if (game.side.you.board.has(info.sq)) owner = 'you';
          else if (game.side.bot.board.has(info.sq)) owner = 'bot';
        } else if (game.side[info.side].board.has(info.sq)) {
          owner = info.side;
        }
        if (owner) {
          const p = document.createElement('div');
          p.className = 'piece ' + owner;
          if (owner === 'you' && byFrom.has(info.sq)) {
            const m = byFrom.get(info.sq);
            p.classList.add('movable');
            if (hintFroms.has(info.sq)) p.classList.add('hint');
            p.addEventListener('click', () => onPick(info.sq));
            p.addEventListener('mouseenter', () => setHover(info.sq));
            p.addEventListener('mouseleave', () => setHover(null));
            if (showValues) cell.appendChild(badge(m));
          }
          cell.appendChild(p);
        }
      }
      board.appendChild(cell);
    }
  }
}

// Highlights the hovered move's destination without rebuilding the board (a rebuild
// between mousedown and mouseup would swallow the click).
function setHover(from) {
  if (game.hover === from) return;
  game.hover = from;
  const cells = $('board').children;
  for (const c of cells) c.classList.remove('target');
  const m = from === null ? null : game.moves.find((x) => x.from === from);
  if (!m) return;
  const t = m.to === EXIT ? { row: 2, col: 5 } : cellOf('you', m.to);
  cells[t.row * 8 + t.col].classList.add('target');
}

function renderDice() {
  const el = $('dice');
  el.innerHTML = '';
  if (!game.dice) return;
  for (const d of game.dice) {
    el.insertAdjacentHTML(
      'beforeend',
      `<svg class="die" viewBox="0 0 32 30"><polygon points="16,2 30,28 2,28"/>${
        d ? '<circle cx="16" cy="9" r="3.2"/>' : ''
      }</svg>`
    );
  }
  el.insertAdjacentHTML('beforeend', `<span class="roll-num">${game.roll}</span>`);
}

function renderPanel() {
  const p = game.history.length ? game.history[game.history.length - 1] : 0.5;
  $('winFill').style.width = 100 * p + '%';
  $('winYou').textContent = game.history.length ? pct(p) : '–';
  $('winBot').textContent = game.history.length ? pct(1 - p) : '–';

  const d = game.decisions;
  if (d.length) {
    const total = d.reduce((a, b) => a + b, 0);
    const avg = total / d.length;
    const bestCount = d.filter((x) => x <= 1e-7).length;
    $('statLoss').textContent = avg.toFixed(3) + ' pts';
    $('statBest').textContent = `${Math.round((100 * bestCount) / d.length)}% of ${d.length}`;
    $('statTotal').textContent = total.toFixed(1) + ' pts';
    $('statAccuracy').textContent = accuracy(avg).toFixed(1);
  } else {
    for (const id of ['statLoss', 'statBest', 'statTotal', 'statAccuracy']) $(id).textContent = '–';
  }
  drawChart();
}

function drawChart() {
  const c = $('winChart');
  const ctx = c.getContext('2d');
  const dpr = window.devicePixelRatio || 1;
  const w = c.clientWidth, h = c.clientHeight;
  if (c.width !== w * dpr) { c.width = w * dpr; c.height = h * dpr; }
  ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
  ctx.clearRect(0, 0, w, h);
  const style = getComputedStyle(document.documentElement);
  ctx.strokeStyle = style.getPropertyValue('--line');
  ctx.setLineDash([3, 3]);
  ctx.beginPath();
  ctx.moveTo(0, h / 2);
  ctx.lineTo(w, h / 2);
  ctx.stroke();
  ctx.setLineDash([]);
  const hist = game.history;
  if (hist.length < 2) return;
  ctx.strokeStyle = style.getPropertyValue('--accent');
  ctx.lineWidth = 2;
  ctx.beginPath();
  hist.forEach((p, i) => {
    const x = (i / (hist.length - 1)) * w;
    const y = (1 - p) * (h - 4) + 2;
    i ? ctx.lineTo(x, y) : ctx.moveTo(x, y);
  });
  ctx.stroke();
}

function addLog(mover, roll, m, rating, lossPts) {
  const li = document.createElement('li');
  li.className = mover;
  const showRating = mover === 'bot' || $('showRating').checked;
  const left = `<span><span class="who">${mover === 'you' ? 'You' : 'Bot'}</span> ${roll}: ${
    m ? describe(m) : 'pass'
  }</span>`;
  let right = '';
  if (rating && showRating) {
    const loss = lossPts && lossPts > 1e-7 ? ` −${lossPts.toFixed(1)}` : '';
    right = `<span class="tag ${rating}">${rating}${loss}</span>`;
  }
  li.innerHTML = left + right;
  $('log').prepend(li);
}

// ---------- wiring ----------

$('newGame').addEventListener('click', newGame);
$('rollBtn').addEventListener('click', () => game && game.phase === 'await-roll' && doRoll());
$('hintBtn').addEventListener('click', () => {
  if (!game || game.phase !== 'await-move') return;
  game.hint = true;
  renderBoard();
});
$('showValues').addEventListener('change', () => game && renderBoard());
document.addEventListener('keydown', (e) => {
  if ((e.key === ' ' || e.key === 'Enter') && game && game.phase === 'await-roll') {
    e.preventDefault();
    doRoll();
  }
});
window.addEventListener('resize', () => game && drawChart());
