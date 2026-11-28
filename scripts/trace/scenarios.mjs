// Minimal single-actor Level_NN definitions for FT-07/08/11/31/32 lockstep scenarios.
// No Delay 0 (which never spawns in BH2.exe / SPEC-GAME-003): Delay 1 spawns on tick 1.
// Levels 95..99 (apc1, tank, squad, c130, jet) have NO Aggression line on purpose: they are the 300x5 regression baseline and test the
// missing-line default (L23): the original then keeps the raw .data values 1,3,3,3 (0x43b060..0x43b06c) and the fire windows stay shut.
// The long scenarios (levels 85..94, T1-c) carry AGG so the tank / APC aim window, the jet return window (orig state 9 is the only way
// to orig 0xC / 0xD) and the cobra gun window are open (L34); only the parse branch (0x429e97) adds the +320 / +500 / +40 offsets.
const AGG = 'Aggression 1 3 3 3\r\n';
const head = (agg) => `Ammo 400 5 10 0\r\n${agg ? AGG : ''}Daytime\r\n`;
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
    input: { ticks: 1500, events: [{ tick: 10, key: 'B' }] },
  },
  sides: { name: 'sides', levelNo: 84, kind: 'tank', ticks: 300, text: `${head(false)}Object TANK\r\nNorth\r\nDelay 1\r\nObject APC1\r\nEast\r\nDelay 1\r\nEnd\r\n` },
  'ch53-long': { name: 'ch53-long', levelNo: 82, kind: 'ch53', ticks: 1500, text: `${head(true)}Object CH53\r\nDelay 1\r\nEnd\r\n` },
};
