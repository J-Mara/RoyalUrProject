'use strict';

// All rules and values come from the server (/api/analyze); this file only draws the
// board, rolls dice, and keeps score.
//
// Every move or pass is recorded as an entry holding the position before it, so the
// log, the ratings, the chart, review and rewinding are all derived from game.entries.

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
const accuracy = (avgLossPts) => 100 * Math.exp(-avgLossPts / 0.4);

let game = null;
let gameToken = 0;

// ---------- settings (remembered in this browser) ----------

const SETTINGS = {
  botLevel: ['value', '0.75'],
  firstPlayer: ['value', 'random'],
  ratingsMode: ['value', 'live'],
  showWin: ['checked', true],
  showBest: ['checked', true],
  showValues: ['checked', false],
  autoRoll: ['checked', false],
  showCard: ['checked', false],
};

function loadSettings() {
  let saved = {};
  try {
    saved = JSON.parse(localStorage.getItem('ur-settings') || '{}');
  } catch (e) {
    saved = {};
  }
  for (const [id, [prop, def]] of Object.entries(SETTINGS)) $(id)[prop] = id in saved ? saved[id] : def;
}

function saveSettings() {
  const out = {};
  for (const [id, [prop]] of Object.entries(SETTINGS)) out[id] = $(id)[prop];
  try {
    localStorage.setItem('ur-settings', JSON.stringify(out));
  } catch (e) {
    /* storage unavailable: settings just won't persist */
  }
}

const ratingsVisible = () => $('ratingsMode').value === 'live' || (game && game.over);
const winVisible = () => $('showWin').checked || (game && game.over);

// ---------- board geometry ----------

// Physical cell of a path square for a side. Rows: 0 = bot lane, 1 = shared, 2 = your lane.
function cellOf(side, sq) {
  const col = sq <= 4 ? 4 - sq : sq <= 12 ? sq - 5 : 20 - sq;
  const row = sq >= 5 && sq <= 12 ? 1 : side === 'you' ? 2 : 0;
  return { row, col };
}

// Cell for a move endpoint: square 0 is the start pile, EXIT the home pile.
function endpointCell(side, sq) {
  const row = side === 'you' ? 2 : 0;
  if (sq === 0) return { row, col: 4 };
  if (sq === EXIT) return { row, col: 5 };
  return cellOf(side, sq);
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

const finishedOf = (side) => PIECES - side.waiting - side.board.size;
const squares = (set) => (set.size ? [...set].sort((a, b) => a - b).join(',') : '-');
const parseSquares = (text) => new Set(text === '-' ? [] : text.split(',').map(Number));
const pct = (p) => (100 * p).toFixed(1) + '%';
const cloneSides = (s) => ({
  you: { board: new Set(s.you.board), waiting: s.you.waiting },
  bot: { board: new Set(s.bot.board), waiting: s.bot.waiting },
});

function rate(lossPts) {
  for (const [limit, name] of RATINGS) if (lossPts <= limit) return name;
  return 'Blunder';
}

function describe(m) {
  const from = m.from === 0 ? 'in' : m.from;
  const to = m.to === EXIT ? 'off' : m.to;
  return `${from}→${to}${m.capture ? ' ×' : ''}${m.extra ? ' ✦' : ''}`;
}

// The rule card's choice: highest card score, ties to the most advanced piece (as in
// `ur heval`). -1 if the server sent no card scores.
function cardPick(moves) {
  if (!moves.length || !moves[0].card) return -1;
  let best = 0;
  moves.forEach((m, i) => {
    const s = m.card.score + 1e-6 * m.from;
    const b = moves[best].card.score + 1e-6 * moves[best].from;
    if (s > b) best = i;
  });
  return best;
}

const bestIndex = (moves) => moves.reduce((b, m, i) => (m.value > moves[b].value ? i : b), 0);

async function analyze(sides, mover) {
  const me = sides[mover];
  const them = sides[other(mover)];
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
    entries: [],
    over: false,
    winner: null,
    review: null, // index into entries while reviewing
    mistake: null, // entry index of your last non-best move, for the banner
    undos: 0,
  };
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
    a = await analyze(game.side, game.turn);
  } catch (e) {
    setStatus('Server error: ' + e.message + ' (is ./build/ur serve running?)');
    return;
  }
  if (token !== game.token) return;
  game.analysis = a;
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
  const dice = Array.from({ length: 4 }, () => (Math.random() < 0.5 ? 1 : 0));
  beginDecision(dice);
}

// Sets up the decision for the current mover with the given dice.
function beginDecision(dice) {
  const token = game.token;
  game.dice = dice;
  game.roll = dice.reduce((a, b) => a + b, 0);
  game.moves = game.analysis.rolls[game.roll].moves;
  const who = game.turn === 'you' ? 'You' : 'Bot';

  if (game.moves.length === 0) {
    game.phase = 'passing';
    setStatus(`${who} rolled ${game.roll}: ${game.roll === 0 ? 'no move' : 'no legal move'}, turn passes.`);
    record(null);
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
    setTimeout(() => token === game.token && applyMove(botChoice(game.moves)), 750);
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

// Records the current decision (m = chosen move, or null for a pass).
function record(m) {
  const moves = game.moves;
  const best = moves.length ? bestIndex(moves) : -1;
  const chosen = m ? moves.indexOf(m) : -1;
  const v = game.analysis.value;
  game.entries.push({
    mover: game.turn,
    side: cloneSides(game.side),
    analysis: game.analysis,
    dice: game.dice,
    roll: game.roll,
    moves,
    chosen,
    best,
    lossPts: m ? (moves[best].value - m.value) * 100 : 0,
    pYou: game.turn === 'you' ? v : 1 - v, // before the roll
  });
  return game.entries.length - 1;
}

function applyMove(m) {
  const mover = game.turn;
  const idx = record(m);
  const e = game.entries[idx];
  if (mover === 'you') game.mistake = e.moves.length > 1 && e.lossPts > 1e-7 ? idx : null;

  game.side[mover] = { board: parseSquares(m.after.mine), waiting: m.after.mw };
  game.side[other(mover)] = { board: parseSquares(m.after.theirs), waiting: m.after.tw };
  game.moves = [];
  game.hover = null;

  if (finishedOf(game.side[mover]) === PIECES) {
    game.over = true;
    game.winner = mover;
    game.phase = 'over';
    const s = summary('you');
    setStatus(
      (mover === 'you' ? 'You win!' : 'The bot wins.') +
        (s.n ? ` Your accuracy ${s.acc.toFixed(1)} (avg loss ${s.avg.toFixed(3)} pts over ${s.n} decisions).` : '')
    );
    render();
    return;
  }
  if (!m.extra) game.turn = other(mover);
  else setStatus(`${mover === 'you' ? 'You' : 'Bot'} landed on a rosette: roll again.`);
  startTurn();
}

function onPick(from) {
  if (game.phase !== 'await-move' || game.review !== null) return;
  const m = game.moves.find((x) => x.from === from);
  if (m) applyMove(m);
}

// Rewinds the game to just before entry i: same position, same roll, decide again.
function rewindTo(i) {
  const e = game.entries[i];
  game.token = ++gameToken; // cancels pending bot moves / turn changes
  game.entries = game.entries.slice(0, i);
  game.side = cloneSides(e.side);
  game.turn = e.mover;
  game.analysis = e.analysis;
  game.over = false;
  game.winner = null;
  game.review = null;
  game.mistake = null;
  game.hint = false;
  game.undos++;
  setStatus('Rewound. ' + (e.mover === 'you' ? 'Choose again.' : 'The bot moves again.'));
  beginDecision(e.dice);
}

function undo() {
  for (let i = game.entries.length - 1; i >= 0; i--) {
    const e = game.entries[i];
    if (e.mover === 'you' && e.moves.length > 1) return rewindTo(i);
  }
}

// Stats for one player's real decisions (2+ legal moves).
function summary(who) {
  const losses = game.entries.filter((e) => e.mover === who && e.moves.length > 1).map((e) => e.lossPts);
  const n = losses.length;
  const total = losses.reduce((a, b) => a + b, 0);
  const avg = n ? total / n : 0;
  return { n, total, avg, acc: accuracy(avg), best: losses.filter((x) => x <= 1e-7).length };
}

// ---------- review ----------

function openReview(i) {
  if (!game || i < 0 || i >= game.entries.length) return;
  game.review = i;
  render();
  $('reviewBar').scrollIntoView({ block: 'nearest' });
}

function closeReview() {
  game.review = null;
  render();
}

// ---------- rendering ----------

function setStatus(text) {
  if (game) game.status = text;
  $('status').textContent = text;
}

// Card points: signed integer (fractions only if the card has them).
const fmtPts = (p) => (p > 0 ? '+' : p < 0 ? '−' : '') + String(Math.round(Math.abs(p) * 100) / 100);

// Loss in points for display: two decimals below 1 so small losses don't show as 0.0.
const fmtLoss = (x) => (x < 1 ? x.toFixed(2) : x.toFixed(1));

function render() {
  if (!game) return;
  const reviewing = game.review !== null;
  const e = reviewing ? game.entries[game.review] : null;
  const sides = reviewing ? e.side : game.side;

  $('status').textContent = reviewing
    ? `Reviewing move ${game.review + 1}. The game continues when you go back.`
    : game.status || '';
  renderBoard(sides, reviewing ? e : null);
  renderDice(reviewing ? e.dice : game.dice, reviewing ? e.roll : game.roll);
  renderReviewBar();
  renderMistake();
  renderCard(reviewing ? e : null);
  renderPanel();
  renderLog();

  const idle = reviewing || game.over;
  $('rollBtn').disabled = idle || game.phase !== 'await-roll';
  $('hintBtn').disabled = idle || game.phase !== 'await-move' || game.moves.length < 2;
  $('undoBtn').disabled = !game.entries.some((x) => x.mover === 'you' && x.moves.length > 1);
  const label = (s) => `waiting ${sides[s].waiting} · finished ${finishedOf(sides[s])}`;
  $('botCount').textContent = label('bot');
  $('youCount').textContent = label('you');
}

// review: the entry being reviewed (marks its played and best moves), or null for play.
function renderBoard(sides, review) {
  const board = $('board');
  board.innerHTML = '';
  game.hover = null;
  const yourMoves = !review && game.phase === 'await-move' ? game.moves : [];
  const byFrom = new Map(yourMoves.map((m) => [m.from, m]));
  const best = yourMoves.length ? Math.max(...yourMoves.map((m) => m.value)) : null;
  const showValues = $('showValues').checked;
  const hintFroms = game.hint ? new Set(yourMoves.filter((m) => m.value === best).map((m) => m.from)) : new Set();

  // Cell markers: [class, cell].
  const marks = [];
  if (review) {
    if (review.chosen >= 0) {
      const m = review.moves[review.chosen];
      marks.push(['mark-played', endpointCell(review.mover, m.from)], ['mark-played', endpointCell(review.mover, m.to)]);
    }
    if (review.best >= 0 && review.best !== review.chosen && reviewShowsBest(review)) {
      const m = review.moves[review.best];
      marks.push(['mark-best', endpointCell(review.mover, m.from)], ['mark-best', endpointCell(review.mover, m.to)]);
    }
  } else {
    const last = game.entries.length ? game.entries[game.entries.length - 1] : null;
    if (last && last.chosen >= 0) {
      const m = last.moves[last.chosen];
      marks.push(['last-from', endpointCell(last.mover, m.from)], ['last-to', endpointCell(last.mover, m.to)]);
    }
  }

  const showCard = $('showCard').checked;
  const cardChoice = yourMoves.length ? cardPick(yourMoves) : -1;
  const badge = (m) => {
    const frag = document.createDocumentFragment();
    if (showValues) {
      const b = document.createElement('span');
      b.className = 'badge' + (m.value === best ? ' best' : '');
      b.textContent = pct(m.value);
      frag.appendChild(b);
    }
    if (showCard && m.card) {
      const c = document.createElement('span');
      c.className = 'badge card-badge' + (yourMoves[cardChoice] === m ? ' card-pick' : '');
      c.textContent = (yourMoves[cardChoice] === m ? '★ ' : '') + fmtPts(m.card.score);
      c.title = m.card.parts.map(([l, p]) => `${l}: ${fmtPts(p)}`).join('\n');
      frag.appendChild(c);
    }
    return frag;
  };

  for (let row = 0; row < 3; row++) {
    for (let col = 0; col < 8; col++) {
      const info = cellInfo(row, col);
      const cell = document.createElement('div');
      cell.className = 'cell';
      for (const [cls, c] of marks) if (c.row === row && c.col === col) cell.classList.add(cls);

      if (info.pile) {
        cell.classList.add('pile');
        const s = sides[info.side];
        const n = info.pile === 'start' ? s.waiting : finishedOf(s);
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
          cell.appendChild(badge(byFrom.get(0)));
        }
      } else {
        if (ROSETTES.has(info.sq)) cell.classList.add('rosette');
        cell.title = `square ${info.sq}`;
        let owner = null;
        if (info.side === null) {
          if (sides.you.board.has(info.sq)) owner = 'you';
          else if (sides.bot.board.has(info.sq)) owner = 'bot';
        } else if (sides[info.side].board.has(info.sq)) {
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
            cell.appendChild(badge(m));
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
  const t = endpointCell('you', m.to);
  cells[t.row * 8 + t.col].classList.add('target');
}

function renderDice(dice, roll) {
  const el = $('dice');
  el.innerHTML = '';
  if (!dice) return;
  for (const d of dice) {
    el.insertAdjacentHTML(
      'beforeend',
      `<svg class="die" viewBox="0 0 32 30"><polygon points="16,2 30,28 2,28"/>${
        d ? '<circle cx="16" cy="9" r="3.2"/>' : ''
      }</svg>`
    );
  }
  el.insertAdjacentHTML('beforeend', `<span class="roll-num">${roll}</span>`);
}

// In review, the best move and ratings are shown only when ratings are visible, or for
// your own mistakes when "show best move after a mistake" is on.
function reviewShowsBest(e) {
  return ratingsVisible() || (e.mover === 'you' && $('showBest').checked);
}

function renderReviewBar() {
  const bar = $('reviewBar');
  if (game.review === null) {
    bar.hidden = true;
    return;
  }
  bar.hidden = false;
  const i = game.review;
  const e = game.entries[i];
  const who = e.mover === 'you' ? 'You' : 'Bot';
  let text = `Move ${i + 1} of ${game.entries.length}: ${who} rolled ${e.roll}, `;
  if (e.chosen < 0) {
    text += 'no move (pass).';
  } else {
    const m = e.moves[e.chosen];
    text += `played <span class="played">${describe(m)}</span>`;
    if (e.moves.length === 1) {
      text += ' (forced).';
    } else if (reviewShowsBest(e)) {
      const b = e.moves[e.best];
      if (e.best === e.chosen) {
        text += ` — the best move (${pct(m.value)}).`;
      } else {
        text += ` (${pct(m.value)}); best was <span class="bestmove">${describe(b)}</span> (${pct(b.value)})`;
        if (ratingsVisible()) text += `: ${rate(e.lossPts)} −${e.lossPts.toFixed(2)}`;
        text += '.';
      }
    } else {
      text += '.';
    }
  }
  $('reviewText').innerHTML = text;
  $('revPrev').disabled = i === 0;
  $('revNext').disabled = i === game.entries.length - 1;
}

// Lists the card score of every legal move in the current decision (or the reviewed one).
function renderCard(review) {
  const panel = $('cardPanel');
  const moves = review ? review.moves : game.phase === 'await-move' ? game.moves : [];
  if (!$('showCard').checked || moves.length === 0 || !moves[0].card) {
    panel.hidden = true;
    return;
  }
  panel.hidden = false;
  const pick = cardPick(moves);
  const showBest = review ? reviewShowsBest(review) : false;
  const best = bestIndex(moves);
  const list = $('cardList');
  list.innerHTML = '';
  const order = moves.map((m, i) => i).sort((a, b) => moves[b].card.score - moves[a].card.score);
  for (const i of order) {
    const m = moves[i];
    const li = document.createElement('li');
    if (i === pick) li.className = 'pick';
    const parts = m.card.parts
      .map(([label, p]) => `<span class="part ${p < 0 ? 'neg' : 'pos'}">${label} ${fmtPts(p)}</span>`)
      .join(' ');
    let tags = '';
    if (i === pick) tags += '<span class="tag Card">★ card</span>';
    if (review && i === review.chosen) tags += '<span class="tag Played">played</span>';
    if (showBest && i === best) tags += '<span class="tag Best">best</span>';
    li.innerHTML = `<span class="mv">${describe(m)}</span><span class="total">${fmtPts(m.card.score)}</span>` +
      `<span class="parts">${parts || '<span class="part">no points</span>'}</span>${tags}`;
    list.appendChild(li);
  }
}

function renderMistake() {
  const el = $('mistake');
  const i = game.mistake;
  if (i === null || game.review !== null || !$('showBest').checked || !game.entries[i]) {
    el.hidden = true;
    return;
  }
  const e = game.entries[i];
  const m = e.moves[e.chosen];
  const b = e.moves[e.best];
  const head = ratingsVisible() ? `${rate(e.lossPts)} (−${e.lossPts.toFixed(2)} pts)` : 'Not the best move';
  el.innerHTML =
    `<b>${head}:</b> you played ${describe(m)} with a ${e.roll}; ` +
    `the best move was <b>${describe(b)}</b> (${pct(b.value)} vs ${pct(m.value)}). ` +
    `<button id="mistakeReview">Show on board</button>`;
  el.hidden = false;
  $('mistakeReview').addEventListener('click', () => openReview(i));
}

function renderPanel() {
  const showWin = winVisible();
  // Win probability before each move, plus the current position.
  const hist = game.entries.map((e) => e.pYou);
  if (game.over) hist.push(game.winner === 'you' ? 1 : 0);
  else if (game.analysis && game.phase !== 'analyzing')
    hist.push(game.turn === 'you' ? game.analysis.value : 1 - game.analysis.value);
  const p = hist.length ? hist[hist.length - 1] : 0.5;
  $('winFill').style.width = (showWin ? 100 * p : 50) + '%';
  $('winYou').textContent = showWin && hist.length ? pct(p) : '–';
  $('winBot').textContent = showWin && hist.length ? pct(1 - p) : '–';
  drawChart(showWin ? hist : []);

  const visible = ratingsVisible();
  $('statsHidden').hidden = visible;
  for (const who of ['you', 'bot']) {
    const s = summary(who);
    const suffix = who === 'you' ? 'You' : 'Bot';
    const show = visible && s.n > 0;
    $('acc' + suffix).textContent = show ? s.acc.toFixed(1) : '–';
    $('loss' + suffix).textContent = show ? s.avg.toFixed(3) : '–';
    $('best' + suffix).textContent = show ? `${Math.round((100 * s.best) / s.n)}% of ${s.n}` : '–';
    $('total' + suffix).textContent = show ? s.total.toFixed(1) + ' pts' : '–';
  }
}

function drawChart(hist) {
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
  if (game.review !== null) {
    // Marker for the move being reviewed.
    const x = (game.review / (hist.length - 1)) * w;
    ctx.strokeStyle = style.getPropertyValue('--muted');
    ctx.lineWidth = 1;
    ctx.beginPath();
    ctx.moveTo(x, 0);
    ctx.lineTo(x, h);
    ctx.stroke();
  }
}

function renderLog() {
  const log = $('log');
  log.innerHTML = '';
  const visible = ratingsVisible();
  game.entries.forEach((e, i) => {
    const li = document.createElement('li');
    li.className = e.mover + (game.review === i ? ' current' : '');
    const m = e.chosen >= 0 ? e.moves[e.chosen] : null;
    let right = '';
    if (m && e.moves.length === 1) {
      right = visible ? '<span class="tag Forced">Forced</span>' : '';
    } else if (m && visible) {
      const r = rate(e.lossPts);
      const loss = e.lossPts > 1e-7 ? ` −${fmtLoss(e.lossPts)}` : '';
      right = `<span class="tag ${r}">${r}${loss}</span>`;
    } else if (m && e.mover === 'you' && e.lossPts > 1e-7 && $('showBest').checked) {
      right = '<span class="tag Hidden">not best</span>';
    }
    li.innerHTML = `<span><span class="num">${i + 1}.</span> <span class="who">${
      e.mover === 'you' ? 'You' : 'Bot'
    }</span> ${e.roll}: ${m ? describe(m) : 'pass'}</span>${right}`;
    li.addEventListener('click', () => openReview(i));
    log.prepend(li);
  });
}

// ---------- wiring ----------

$('newGame').addEventListener('click', newGame);
$('rollBtn').addEventListener('click', () => game && game.phase === 'await-roll' && game.review === null && doRoll());
$('hintBtn').addEventListener('click', () => {
  if (!game || game.phase !== 'await-move') return;
  game.hint = true;
  render();
});
$('undoBtn').addEventListener('click', () => game && undo());
$('revPrev').addEventListener('click', () => openReview(game.review - 1));
$('revNext').addEventListener('click', () => openReview(game.review + 1));
$('revExit').addEventListener('click', closeReview);
$('revPlay').addEventListener('click', () => rewindTo(game.review));

for (const id of Object.keys(SETTINGS)) {
  $(id).addEventListener('change', () => {
    saveSettings();
    if (game) render();
  });
}

document.addEventListener('keydown', (e) => {
  if (!game || e.target.tagName === 'SELECT') return;
  if (game.review !== null) {
    if (e.key === 'ArrowLeft') openReview(game.review - 1);
    else if (e.key === 'ArrowRight') openReview(game.review + 1);
    else if (e.key === 'Escape') closeReview();
    return;
  }
  if ((e.key === ' ' || e.key === 'Enter') && game.phase === 'await-roll') {
    e.preventDefault();
    doRoll();
  }
});
window.addEventListener('resize', () => game && render());

loadSettings();
