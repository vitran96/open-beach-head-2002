// Minimal single-actor Level_NN definitions for FT-07/08/11/31/32 lockstep scenarios.
// No Delay 0 (which never spawns in BH2.exe / SPEC-GAME-003): Delay 1 spawns on tick 1.
// Levels 95..99 (apc1, tank, squad, c130, jet) have NO Aggression line on purpose: they are the 300x5 regression baseline and test the
// missing-line default (L23): the original then keeps the raw .data values 1,3,3,3 (0x43b060..0x43b06c) and the fire windows stay shut.
// The long scenarios (levels 85..94, T1-c) carry AGG so the tank / APC aim window, the jet return window (orig state 9 is the only way
// to orig 0xC / 0xD) and the cobra gun window are open (L34); only the parse branch (0x429e97) adds the +320 / +500 / +40 offsets.
const AGG = 'Aggression 1 3 3 3\r\n';
const head = (agg) => `Ammo 400 5 10 0\r\n${agg ? AGG : ''}Daytime\r\n`;

// S0-b: the player shoots a driving tank. Aim tables [tick, dx, dy] per seed (6 ticks each, tick 1 = row 1) were tuned on our port
// (the tank path is identical up to the first hit) so the view follows the tank bearing: dx is the cursor offset (loose mode, the ini default),
// dy the pitch offset. MG held 110..249, Space (cannon) at 252, cannon held 258..447. No Aggression line: the tank never fires.
const SHOT_AIM = {
  1: [[1,-320,24],[7,-320,24],[13,-287,24],[19,-10,24],[25,12,24],[31,12,25],[37,13,25],[43,10,25],[49,9,25],[55,1,25],[61,-7,25],[67,-11,25],[73,-14,25],[79,-16,25],[85,-19,26],[91,-21,26],[97,-22,27],[103,-24,27],[109,-25,28],[115,-25,28],[121,-24,29],[127,-24,29],[133,-23,30],[139,-22,30],[145,-20,31],[151,-20,33],[157,-18,34],[163,-17,35],[169,-15,37],[175,-12,38],[181,-8,40],[187,-4,41],[193,4,42],[199,7,43],[205,8,44],[211,8,45],[217,9,47],[223,9,48],[229,9,50],[235,11,51],[241,12,53],[247,13,55],[253,15,57],[259,17,59],[265,16,61],[271,13,62],[277,9,62],[283,3,62],[289,-2,62],[295,1,62],[301,1,62],[307,-1,62],[313,1,62],[319,-1,62],[325,1,62],[331,-1,62],[337,1,62],[343,-1,62],[349,1,62],[355,-1,62],[361,1,62],[367,-1,62],[373,1,62],[379,-1,62],[385,1,62],[391,-1,62],[397,1,62],[403,-1,62],[409,0,62],[415,0,62],[421,0,62],[427,0,62],[433,0,62],[439,0,62],[445,0,62]]
,
  2: [[1,-320,14],[7,-320,14],[13,-189,14],[19,17,14],[25,20,14],[31,23,14],[37,25,14],[43,25,15],[49,26,15],[55,26,15],[61,26,16],[67,26,16],[73,26,17],[79,27,17],[85,27,18],[91,27,18],[97,27,19],[103,28,19],[109,28,19],[115,28,20],[121,29,20],[127,29,20],[133,29,20],[139,31,20],[145,30,21],[151,32,21],[157,31,21],[163,32,21],[169,33,21],[175,33,21],[181,34,22],[187,34,22],[193,34,22],[199,34,22],[205,35,22],[211,35,22],[217,35,23],[223,36,23],[229,35,23],[235,36,23],[241,36,23],[247,36,23],[253,37,23],[259,36,23],[265,37,23],[271,37,23],[277,37,22],[283,37,21],[289,38,20],[295,38,19],[301,37,18],[307,38,17],[313,38,16],[319,38,16],[325,39,15],[331,38,15],[337,39,14],[343,38,14],[349,39,14],[355,39,14],[361,38,13],[367,39,13],[373,39,13],[379,39,13],[385,39,13],[391,39,12],[397,39,12],[403,39,12],[409,39,12],[415,39,12],[421,39,12],[427,39,12],[433,38,13],[439,39,13],[445,35,13]]
,
  4: [[1,-320,21],[7,-319,20],[13,-296,20],[19,-9,20],[25,8,20],[31,8,21],[37,10,21],[43,10,21],[49,11,21],[55,11,22],[61,11,22],[67,11,22],[73,12,23],[79,11,23],[85,12,23],[91,12,24],[97,12,24],[103,12,24],[109,12,25],[115,10,25],[121,9,26],[127,6,26],[133,1,26],[139,-6,27],[145,-9,27],[151,-12,28],[157,-13,28],[163,-16,29],[169,-17,29],[175,-18,30],[181,-20,31],[187,-22,31],[193,-23,32],[199,-23,32],[205,-24,33],[211,-24,34],[217,-25,34],[223,-26,35],[229,-26,36],[235,-27,37],[241,-27,38],[247,-28,39],[253,-29,40],[259,-29,40],[265,-30,41],[271,-35,43],[277,-44,43],[283,-49,44],[289,-50,44],[295,-50,44],[301,-50,44],[307,-50,44],[313,-50,44],[319,-50,44],[325,-50,44],[331,-50,44],[337,-50,44],[343,-50,44],[349,-50,44],[355,-50,44],[361,-50,44],[367,-50,44],[373,-50,44],[379,-50,44],[385,-50,44],[391,-50,44],[397,-50,44],[403,-50,44],[409,-50,44],[415,-50,44],[421,-319,21],[427,-319,21],[433,-309,21],[439,16,21],[445,-2,21]],
  // seeds 3 and 5 have no table: their tank drives 4600..6150 off the player line, outside shell reach (no kill found in ours, K and constant-pitch scans); seed 2 (table above) does not kill either
};
// A seed without a tuned table must fail loudly: falling back to seed 1's aim silently shoots at the wrong tank path (L83).
// Tune new tables with tools/trace/p9/aimtune.mjs. `aim` overrides the table (the tuner passes its partial one).
export const shotInput = (seed, aim = SHOT_AIM[seed]) => {
  if (!aim) throw new Error(`tank-shot: no SHOT_AIM table for seed ${seed} (have ${Object.keys(SHOT_AIM).join(',')}); tune one with tools/trace/p9/aimtune.mjs`);
  return {
    ticks: 450,
    events: [{ tick: 110, lbutton: 1, duration: 140 }, { tick: 252, key: ' ' }, { tick: 258, lbutton: 1, duration: 190 },
      ...aim.map(([tick, dx, dy]) => ({ tick, dx, dy, duration: 6 }))],
  };
};
// input may be a function of the seed (the aim follows the seed's tank path)
export const inputFor = (sc, seed) => (typeof sc.input === 'function' ? sc.input(seed) : sc.input);
export const SCENARIOS = {
  apc1: {
    name: 'apc1',
    levelNo: 95,
    kind: 'apc1',
    ticks: 300,
    text: 'Ammo 400 5 10 0\r\nDaytime\r\nObject APC1\r\nDelay 1\r\nEnd\r\n',
  },
  tank: {
    name: 'tank',
    levelNo: 96,
    kind: 'tank',
    ticks: 300,
    text: 'Ammo 400 5 10 0\r\nDaytime\r\nObject TANK\r\nDelay 1\r\nEnd\r\n',
  },
  squad: {
    name: 'squad',
    levelNo: 97,
    kind: 'soldier',
    ticks: 300,
    text: 'Ammo 400 5 10 0\r\nDaytime\r\nObject C130\r\ntroops1 6\r\npasses 1\r\nDelay 1\r\nEnd\r\n',
  },
  c130: {
    name: 'c130',
    levelNo: 98,
    kind: 'c130',
    ticks: 300,
    text: 'Ammo 400 5 10 0\r\nDaytime\r\nObject C130\r\ntroops1 2\r\nhdrop 2\r\npasses 1\r\nDelay 1\r\nEnd\r\n',
  },
  jet: {
    name: 'jet',
    levelNo: 99,
    kind: 'jet',
    ticks: 300,
    text: 'Ammo 400 5 10 0\r\nDaytime\r\nObject JET\r\nDelay 1\r\nEnd\r\n',
  },
  // T1-c (levels 85..94: real levels of the game, written only into out/trace/game-copy and out/trace/scenarios by report.mjs, never out/wine/game)
  'apc1-long': { name: 'apc1-long', levelNo: 85, kind: 'apc1', ticks: 1500, text: `${head(true)}Object APC1\r\nDelay 1\r\nEnd\r\n` },
  apc2: { name: 'apc2', levelNo: 86, kind: 'apc2', ticks: 1500, text: `${head(true)}Object APC2\r\nDelay 1\r\nEnd\r\n` },
  // apcbox: an APC1 halts and parks inside the box (spawn ring 7500..9547, halt below 2800 from the player), so it never leaves it; a deployed APC2 drives on across the box (orig 3 -> 4 -> 5), 1500 ticks reached orig 4 on only 2 of 5 seeds, hence 2400
  apcbox: { name: 'apcbox', levelNo: 87, kind: 'apc2', ticks: 2400, text: `${head(true)}Object APC2\r\nDelay 1\r\nEnd\r\n` },
  'tank-long': { name: 'tank-long', levelNo: 88, kind: 'tank', ticks: 3000, text: `${head(true)}Object TANK\r\nDelay 1\r\nEnd\r\n` },
  'jet-long': { name: 'jet-long', levelNo: 89, kind: 'jet', ticks: 1500, text: `${head(true)}Object JET\r\nDelay 1\r\nEnd\r\n` },
  ch53: { name: 'ch53', levelNo: 90, kind: 'ch53', ticks: 600, text: `${head(true)}Object CH53\r\nDelay 1\r\nEnd\r\n` },
  cobra: { name: 'cobra', levelNo: 91, kind: 'cobra', ticks: 600, text: `${head(true)}Object COBRA\r\nDelay 1\r\nEnd\r\n` },
  'squad-long': { name: 'squad-long', levelNo: 92, kind: 'soldier', ticks: 1500, text: `${head(true)}Object C130\r\ntroops1 6\r\npasses 1\r\nDelay 1\r\nEnd\r\n` },
  // F2 scenarios (levels 93..94 free in 85..94, 83..84 free below 85; never written to out/wine/game)
  apc3: { name: 'apc3', levelNo: 93, kind: 'apc3', ticks: 1500, text: `${head(true)}Object APC3\r\nDelay 1\r\nEnd\r\n` },
  'tank-apc': { name: 'tank-apc', levelNo: 94, kind: 'tank', ticks: 1500, text: `${head(true)}Object TANK\r\nNorth\r\nDelay 1\r\nObject APC2\r\nNorth\r\nDelay 1\r\nEnd\r\n` },
  bomber: {
    name: 'bomber',
    levelNo: 83,
    kind: 'bomber',
    ticks: 1500,
    text: `${head(false)}Bombers\r\nObject TANK\r\nDelay 1\r\nEnd\r\n`,
    input: { ticks: 1500, events: [{ tick: 10, key: 'b' }] },
  },
  'tank-shot': { name: 'tank-shot', levelNo: 81, kind: 'tank', ticks: 450, text: `${head(false)}Object TANK\r\nDelay 1\r\nEnd\r\n`, input: shotInput },
  sides: { name: 'sides', levelNo: 84, kind: 'tank', ticks: 300, text: `${head(false)}Object TANK\r\nNorth\r\nDelay 1\r\nObject APC1\r\nEast\r\nDelay 1\r\nEnd\r\n` },
  'ch53-long': { name: 'ch53-long', levelNo: 82, kind: 'ch53', ticks: 1500, text: `${head(true)}Object CH53\r\nDelay 1\r\nEnd\r\n` },
};
