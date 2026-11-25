// Minimal single-actor Level_NN definitions for FT-07/08/11/31/32 lockstep scenarios.
// No Delay 0 (which never spawns in BH2.exe / SPEC-GAME-003): Delay 1 spawns on tick 1.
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
};
