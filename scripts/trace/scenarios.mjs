// LEVEL NUMBER ALLOCATION (PLAN-FIDELITY-12 W3). Numbers 1..99 are all taken by shipped levels or older scenarios.
// New distinct level texts take 80, 79, 78 ... (max 11). Byte-identical texts share a number (same text, so one file).
// Numbers 70..80 shadow real levels only inside out/trace/game-copy and out/trace/scenarios; run one report.mjs per process; never SIGKILL it (restore runs on SIGINT/SIGTERM only).
//   scenario        level  shares text with / note
//   wpn-cannon       81    tank-shot (identical text: tank, no Aggression)
//   wpn-cannon-sold  92    squad-long (identical text)
//   wpn-cycle        80    new text (Ammo 400 0 10 0, one empty weapon)
//   wpn-noammo       79    new text (no Ammo line)
//   wpn-cap          78    new text (Ammo 499 19 19 19 + mdrop 4)
//   wpn-missile      81    tank-shot (identical text)
//   wpn-missile-jet  89    jet-long (identical text)
//   wpn-missile-sold 92    squad-long (identical text)
//   pause            81    tank-shot / wpn-cannon (identical text)
//   crate-ring       77    new text (TANK Delay 9000 + two C130 mdrop 4 + Ammo 400 5 10 0)
//   cobra-down       91    cobra (identical text)
//   ch53-down        90    ch53 (identical text)
//   c130-alt         76    new text (alternate flag, drops, far lane)
//   rul13            75    new text (C130 mdrop 4 + JET Delay 158 for countdown reset on pickup)
//   ch53-rul09       73    new text (two CH53s: kill #1 in flight for -6, then kill a released soldier from #2 for -1)
// Status per new scenario (static only; nothing here has run on the original or on ours yet):
//   crate-ring   77  defined; input needs CRATE_AIM (tune with aimtune.mjs --kind crate --scenario crate-ring), throws until tuned
//   cobra-down   91  needs aim table: COBRA_AIM (tune: aimtune.mjs --kind cobra)
//   ch53-down    90  needs aim table: CH53_AIM (tune: aimtune.mjs --kind ch53)
//   ch53-rul09   73  needs aim table: CH53_RUL09_AIM (tune: aimtune.mjs --kind ch53 / --kind soldier --scenario ch53-rul09)
//   c130-alt     76  defined; no input
//   rul13        75  defined; placeholder empty input until tuned on ours
// The wpn-*, pause and wpn-missile* entries below were defined earlier and are not part of this batch.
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
// wpn-missile-jet (WPN-15): one missile press at JET_FIRE aimed by the seed's table (tuned with tools/trace/p9/aimtune.mjs --kind jet).
// No table is tuned yet, so every seed throws; add a seed's entry to JET_AIM once its shot is confirmed on ours (shot below altitude 300).
// Tuned on ours (aimtune --kind jet, FIRE 150, seed 1): the missile hit shatters the jet at tick 193 at altitude ~2000 (not below 300), so item 4 (ExFar below 300) cannot be met; seed 2 not tuned.
const JET_FIRE = 150;   // tick of the missile press
const JET_AIM = { 1: [[1,-320,20],[7,-192,-9],[13,19,-9],[19,16,-9],[25,17,-10],[31,18,-10],[37,18,-10],[43,18,-10],[49,19,-11],[55,20,-11],[61,20,-11],[67,21,-12],[73,21,-12],[79,23,-12],[85,23,-13],[91,23,-13],[97,25,-14],[103,25,-14],[109,27,-15],[115,27,-15],[121,29,-16],[127,30,-17],[133,31,-18],[139,33,-18],[145,35,-19],[151,36,-20],[157,38,-22],[163,41,-23],[169,43,-24],[175,46,-26],[181,49,-28],[187,52,-30],[193,57,-32],[199,-319,20],[205,-319,20],[211,-319,20],[217,-319,20],[223,-319,20],[229,-319,20],[235,-319,20],[241,-319,20],[247,-319,20],[253,-319,20],[259,-319,20],[265,-319,20],[271,-319,20],[277,-319,20],[283,-319,20],[289,-319,20],[295,-319,20],[301,-319,20],[307,-319,20],[313,-319,20],[319,-319,20],[325,-319,20],[331,-319,20],[337,-319,20],[343,-319,20],[349,-319,20],[355,-311,20],[361,16,20],[367,-4,20],[373,2,20],[379,-1,20],[385,-1,20],[391,1,20],[397,-1,20],[403,1,20],[409,-1,20],[415,1,20],[421,-1,20],[427,1,20],[433,-1,20],[439,1,20],[445,-1,20],[451,1,20],[457,-1,20],[463,1,20],[469,-1,20],[475,1,20],[481,-1,20],[487,1,20],[493,-1,20],[499,1,20],[505,-1,20],[511,1,20],[517,-1,20],[523,1,20],[529,-1,20],[535,1,20],[541,-1,20],[547,1,20],[553,-1,20],[559,1,20],[565,-1,20],[571,1,20],[577,-1,20],[583,1,20],[589,-1,20],[595,1,20],[601,-1,20],[607,1,20],[613,-1,20],[619,1,20],[625,-1,20],[631,1,20],[637,-1,20],[643,1,20],[649,-1,20],[655,1,20],[661,-1,20],[667,1,20],[673,-1,20],[679,1,20],[685,-1,20],[691,1,20],[697,-1,20],[703,1,20],[709,-1,20],[715,1,20],[721,-1,20],[727,1,20],[733,-1,20],[739,1,20],[745,-1,20],[751,1,20],[757,-1,20],[763,1,20],[769,-1,20],[775,1,20],[781,-1,20],[787,1,20],[793,-1,20],[799,1,20],[805,-1,20],[811,1,20],[817,-1,20],[823,1,20],[829,-1,20],[835,1,20],[841,-1,20],[847,1,20],[853,-1,20],[859,1,20],[865,-1,20],[871,1,20],[877,-1,20],[883,1,20],[889,-1,20],[895,1,20],[901,-1,20],[907,1,20],[913,-1,20],[919,1,20],[925,-1,20],[931,1,20],[937,-1,20],[943,1,20],[949,-1,20],[955,1,20],[961,-1,20],[967,1,20],[973,-1,20],[979,1,20],[985,-1,20],[991,1,20],[997,-1,20],[1003,1,20],[1009,-1,20],[1015,1,20],[1021,-1,20],[1027,1,20],[1033,-1,20],[1039,1,20],[1045,-1,20],[1051,1,20],[1057,-1,20],[1063,1,20],[1069,-1,20],[1075,1,20],[1081,-1,20],[1087,1,20],[1093,-1,20],[1099,1,20],[1105,-1,20],[1111,1,20],[1117,-1,20],[1123,1,20],[1129,-1,20],[1135,1,20],[1141,-1,20],[1147,1,20],[1153,-1,20],[1159,1,20],[1165,-1,20],[1171,1,20],[1177,-1,20],[1183,1,20],[1189,-1,20],[1195,1,20],[1201,-1,20],[1207,1,20],[1213,-1,20],[1219,1,20],[1225,-1,20],[1231,1,20],[1237,-1,20],[1243,1,20],[1249,-1,20],[1255,1,20],[1261,-1,20],[1267,1,20],[1273,-1,20],[1279,1,20],[1285,-1,20],[1291,1,20],[1297,-1,20],[1303,1,20],[1309,-1,20],[1315,1,20],[1321,-1,20],[1327,1,20],[1333,-1,20],[1339,1,20],[1345,-1,20],[1351,1,20],[1357,-1,20],[1363,1,20],[1369,-1,20],[1375,1,20],[1381,-1,20],[1387,1,20],[1393,-1,20],[1399,1,20],[1405,-1,20],[1411,1,20],[1417,-1,20],[1423,1,20],[1429,-1,20],[1435,1,20],[1441,-1,20],[1447,1,20],[1453,-1,20],[1459,1,20],[1465,-1,20],[1471,1,20],[1477,-1,20],[1483,1,20],[1489,-1,20],[1495,1,20]] };
export const jetInput = (seed, aim = JET_AIM[seed]) => {
  if (!aim) throw new Error(`wpn-missile-jet: no JET_AIM table for seed ${seed} (have ${Object.keys(JET_AIM).join(',') || 'none'}); tune one with tools/trace/p9/aimtune.mjs --kind jet`);
  return { ticks: 1500, events: [{ tick: JET_FIRE, key: 'm' }, ...aim.map(([tick, dx, dy]) => ({ tick, dx, dy, duration: 6 }))] };
};
// R7 (AI-23) cobra-down / ch53-down: one lbutton shot at a flying heli, after its WPN-07 hit gate (cobra 590, ch53 900).
// Tables are empty until tuned on ours with aimtune.mjs --kind cobra|ch53, so every seed throws. Unverified: the ch53 kill must land before the CH53 drops its soldiers (RUL-09 item 2).
const HELI_FIRE = { cobra: 600, ch53: 920 };   // lbutton tick, just after each gate; tune on ours
// Heli tables still empty: BLOCKED. Tried on ours (aimtune --kind cobra|ch53, pitch = -5*atan2(y-629, d)): cobra FIRE 600/1000/1050 and ch53 FIRE 920(old K form)/1000 on seeds 1,2: no kill. The heli is 1000-20000 units away at the fire ticks; the MG does not reach it.
const COBRA_AIM = {
  1: { fire: 750, dur: 250, aim: [[1,-320,25],[7,319,-6],[13,319,-6],[19,214,-6],[25,-6,-6],[31,-9,-6],[37,-10,-7],[43,-9,-7],[49,-10,-7],[55,-11,-7],[61,-10,-7],[67,-11,-8],[73,-11,-8],[79,-12,-8],[85,-12,-9],[91,-12,-9],[97,-13,-9],[103,-14,-10],[109,-14,-10],[115,-14,-10],[121,-15,-11],[127,-16,-11],[133,-17,-12],[139,-17,-13],[145,-19,-13],[151,-19,-14],[157,-20,-15],[163,-17,-16],[169,-13,-17],[175,-8,-18],[181,-1,-20],[187,0,-21],[193,0,-23],[199,0,-26],[205,0,-29],[211,0,-33],[217,0,-38],[223,0,-46],[229,0,-56],[235,0,-73],[241,0,-80],[247,0,-80],[253,1,-80],[259,319,-80],[265,319,-80],[271,311,-80],[277,-16,-63],[283,4,-50],[289,-2,-41],[295,-7,-35],[301,-15,-31],[307,-22,-27],[313,-26,-25],[319,-29,-22],[325,-33,-20],[331,-35,-19],[337,-37,-18],[343,-39,-16],[349,-40,-15],[355,-41,-14],[361,-42,-14],[367,-43,-13],[373,-44,-12],[379,-44,-12],[385,-45,-11],[391,-45,-11],[397,-45,-10],[403,-46,-10],[409,-46,-10],[415,-47,-9],[421,-46,-9],[427,-47,-9],[433,-47,-9],[439,-47,-8],[445,-48,-8],[451,-47,-8],[457,-48,-8],[463,-47,-8],[469,-48,-8],[475,-48,-7],[481,-48,-7],[487,-49,-7],[493,-49,-7],[499,-51,-7],[505,-52,-7],[511,-52,-7],[517,-52,-7],[523,-52,-7],[529,-50,-7],[535,-49,-7],[541,-45,-7],[547,-42,-7],[553,-35,-8],[559,-27,-8],[565,-14,-8],[571,17,-8],[577,26,-9],[583,32,-9],[589,36,-9],[595,40,-10],[601,42,-10],[607,44,-11],[613,48,-11],[619,49,-11],[625,52,-12],[631,54,-12],[637,56,-13],[643,59,-13],[649,62,-14],[655,64,-14],[661,66,-15],[667,70,-16],[673,72,-16],[679,71,-17],[685,68,-17],[691,64,-18],[697,59,-19],[703,51,-19],[709,43,-20],[715,34,-21],[721,26,-21],[727,18,-22],[733,13,-22],[739,8,-22],[745,4,-22],[751,-11,-22],[757,-12,-22],[763,-9,-22],[769,-3,-21],[775,-3,-20],[781,-8,-20],[787,-10,-20],[793,-5,-20],[799,11,-21],[805,15,-21],[811,14,-22],[817,3,-22]] },
  2: { fire: 700, dur: 300, aim: [[1,-320,25],[7,-248,-5],[13,-21,-5],[19,-16,-5],[25,-18,-5],[31,-17,-5],[37,-18,-5],[43,-18,-5],[49,-19,-5],[55,-19,-5],[61,-19,-6],[67,-20,-6],[73,-20,-6],[79,-21,-6],[85,-22,-6],[91,-22,-6],[97,-22,-6],[103,-23,-7],[109,-24,-7],[115,-24,-7],[121,-25,-7],[127,-26,-7],[133,-26,-8],[139,-28,-8],[145,-28,-8],[151,-29,-8],[157,-30,-9],[163,-31,-9],[169,-33,-9],[175,-33,-10],[181,-35,-10],[187,-36,-10],[193,-35,-11],[199,-30,-11],[205,-25,-12],[211,-20,-12],[217,-17,-13],[223,-14,-14],[229,-9,-15],[235,2,-16],[241,1,-17],[247,0,-18],[253,0,-20],[259,0,-21],[265,0,-23],[271,0,-26],[277,0,-29],[283,0,-33],[289,0,-38],[295,-2,-45],[301,-1,-55],[307,-1,-67],[313,1,-80],[319,-1,-80],[325,1,-80],[331,-1,-80],[337,1,-80],[343,-1,-80],[349,1,-80],[355,73,-80],[361,319,-80],[367,319,-80],[373,308,-80],[379,-123,-80],[385,-210,-80],[391,86,-80],[397,168,-80],[403,101,-80],[409,63,-80],[415,45,-80],[421,33,-80],[427,26,-80],[433,21,-80],[439,17,-80],[445,16,-66],[451,13,-54],[457,11,-46],[463,10,-39],[469,8,-34],[475,8,-30],[481,6,-27],[487,6,-25],[493,6,-23],[499,5,-21],[505,4,-19],[511,5,-18],[517,4,-17],[523,3,-16],[529,4,-15],[535,3,-14],[541,11,-14],[547,21,-13],[553,29,-12],[559,36,-12],[565,42,-11],[571,48,-11],[577,51,-11],[583,54,-10],[589,57,-10],[595,58,-10],[601,60,-10],[607,59,-10],[613,60,-10],[619,58,-10],[625,57,-10],[631,54,-11],[637,50,-11],[643,44,-11],[649,39,-12],[655,34,-12],[661,28,-13],[667,24,-14],[673,20,-14],[679,16,-15],[685,12,-16],[691,7,-17],[697,-2,-18],[703,1,-20],[709,-1,-21],[715,1,-23],[721,-1,-25],[727,1,-28],[733,2,-31],[739,-1,-34],[745,-1,-38],[751,1,-43]] },
  3: { fire: 700, dur: 300, aim: [[1,-320,25],[7,319,-6],[13,114,-6],[19,20,-6],[25,18,-6],[31,18,-6],[37,19,-6],[43,19,-6],[49,20,-7],[55,20,-7],[61,21,-7],[67,21,-7],[73,22,-7],[79,23,-8],[85,23,-8],[91,25,-8],[97,25,-8],[103,26,-9],[109,26,-9],[115,28,-9],[121,29,-10],[127,30,-10],[133,32,-11],[139,32,-11],[145,35,-12],[151,36,-12],[157,37,-13],[163,40,-14],[169,42,-14],[175,44,-15],[181,47,-16],[187,50,-17],[193,53,-18],[199,49,-20],[205,44,-21],[211,39,-23],[217,35,-26],[223,30,-29],[229,27,-33],[235,22,-38],[241,18,-45],[247,8,-56],[253,2,-72],[259,1,-80],[265,1,-80],[271,0,-80],[277,-319,-80],[283,-319,-80],[289,-311,-80],[295,16,-64],[301,-4,-50],[307,2,-42],[313,-1,-36],[319,-1,-31],[325,1,-28],[331,-1,-25],[337,1,-22],[343,-1,-21],[349,1,-19],[355,-1,-18],[361,1,-16],[367,-1,-15],[373,1,-14],[379,1,-14],[385,11,-13],[391,21,-12],[397,30,-12],[403,37,-11],[409,43,-11],[415,48,-10],[421,52,-10],[427,56,-10],[433,57,-10],[439,60,-9],[445,60,-9],[451,61,-9],[457,61,-9],[463,59,-10],[469,58,-10],[475,56,-10],[481,52,-10],[487,46,-11],[493,40,-11],[499,35,-12],[505,30,-12],[511,25,-13],[517,22,-14],[523,16,-14],[529,14,-15],[535,8,-16],[541,-1,-17],[547,-9,-19],[553,-13,-20],[559,-15,-22],[565,-17,-25],[571,-13,-27],[577,-4,-30],[583,-1,-33],[589,1,-36],[595,-1,-39],[601,1,-42],[607,-1,-45],[613,1,-48],[619,2,-50],[625,5,-51],[631,-2,-52],[637,-18,-52],[643,-18,-52],[649,-7,-52],[655,15,-52],[661,16,-51],[667,5,-51],[673,-15,-52],[679,-15,-52],[685,2,-52],[691,16,-52],[697,11,-51],[703,-3,-52],[709,-5,-55]] },
};
const CH53_AIM = {
  1: { fire: 160, aim: [[1,-320,25],[7,319,-14],[13,319,-15],[19,214,-15],[25,-6,-15],[31,-9,-16],[37,-10,-16],[43,-9,-17],[49,-10,-17],[55,-11,-18],[61,-10,-18],[67,-11,-19],[73,-11,-19],[79,-12,-20],[85,-12,-21],[91,-12,-21],[97,-13,-22],[103,-14,-23],[109,-14,-24],[115,-14,-25],[121,-16,-26],[127,-16,-27],[133,-13,-29],[139,-10,-30],[145,6,-32],[151,14,-34],[157,19,-36],[163,23,-38],[169,26,-41],[175,29,-44],[181,32,-47],[187,36,-51]] },
  2: { fire: 910, dur: 250, aim: [[1,-320,25],[7,-248,-11],[13,-21,-11],[19,-16,-12],[25,-18,-12],[31,-17,-12],[37,-18,-12],[43,-18,-13],[49,-19,-13],[55,-19,-13],[61,-19,-13],[67,-20,-14],[73,-20,-14],[79,-21,-14],[85,-22,-15],[91,-22,-15],[97,-22,-15],[103,-23,-16],[109,-24,-16],[115,-24,-17],[121,-25,-17],[127,-26,-18],[133,-26,-18],[139,-28,-19],[145,-28,-20],[151,-29,-20],[157,-30,-21],[163,-31,-22],[169,-33,-22],[175,-33,-23],[181,-35,-24],[187,-36,-25],[193,-38,-26],[199,-39,-27],[205,-41,-29],[211,-43,-30],[217,-45,-31],[223,-48,-33],[229,-50,-35],[235,-52,-37],[241,-56,-39],[247,-58,-41],[253,-63,-43],[259,-66,-46],[265,-71,-49],[271,-75,-52],[277,-80,-56],[283,-86,-59],[289,-91,-63],[295,-97,-67],[301,-102,-70],[307,-106,-72],[313,-110,-74],[319,-111,-74],[325,-110,-72],[331,-103,-69],[337,-94,-64],[343,-80,-59],[349,-64,-54],[355,-46,-50],[361,-18,-46],[367,33,-43],[373,47,-40],[379,56,-38],[385,61,-36],[391,66,-35],[397,68,-33],[403,70,-33],[409,72,-32],[415,72,-32],[421,73,-32],[427,72,-32],[433,71,-33],[439,69,-34],[445,67,-35],[451,63,-37],[457,58,-39],[463,50,-42],[469,43,-45],[475,36,-48],[481,28,-52],[487,21,-58],[493,7,-64],[499,-16,-71],[505,-25,-80],[511,-33,-80],[517,-40,-80],[523,-49,-80],[529,-62,-80],[535,-88,-80],[541,-145,-80],[547,-319,-80],[553,-319,-80],[559,-168,-80],[565,-88,-80],[571,-63,-80],[577,-49,-80],[583,-40,-80],[589,-32,-79],[595,-28,-67],[601,-23,-57],[607,-20,-48],[613,-17,-41],[619,-15,-34],[625,-13,-29],[631,-12,-24],[637,-9,-19],[643,-8,-15],[649,-5,-10],[655,-11,-6],[661,-11,-2],[667,5,2],[673,13,4],[679,14,5],[685,9,6],[691,-5,7],[697,-8,8],[703,5,9],[709,10,10],[715,1,10],[721,-1,10],[727,1,10],[733,-1,10],[739,1,10],[745,-1,10],[751,1,10],[757,-1,10],[763,1,10],[769,-1,10],[775,1,10],[781,-1,10],[787,1,10],[793,-1,10],[799,1,10],[805,-1,10],[811,1,10],[817,-1,10],[823,1,10],[829,-1,10],[835,2,10],[841,-7,9],[847,-10,8],[853,-4,7],[859,11,5],[865,15,3],[871,13,2],[877,-2,0],[883,-11,-1],[889,-11,-3],[895,-5,-5],[901,6,-7],[907,2,-9],[913,-11,-12],[919,-15,-14],[925,-13,-16],[931,0,-18],[937,14,-19]] },
  3: { fire: 160, aim: [[1,-320,25],[7,319,-13],[13,114,-14],[19,20,-14],[25,18,-14],[31,18,-15],[37,19,-15],[43,19,-16],[49,20,-16],[55,20,-16],[61,21,-17],[67,21,-17],[73,22,-18],[79,23,-19],[85,23,-19],[91,25,-20],[97,25,-20],[103,26,-21],[109,26,-22],[115,28,-23],[121,29,-24],[127,30,-25],[133,31,-26],[139,34,-27],[145,36,-28],[151,39,-29],[157,42,-31],[163,47,-32],[169,50,-34],[175,55,-36],[181,59,-38],[187,64,-40],[193,67,-41],[199,69,-41]] },
};
const heliInput = (kind, table) => (seed, entry = table[seed]) => {
  if (!entry) throw new Error(`${kind}-down: no aim table for seed ${seed} (have ${Object.keys(table).join(',') || 'none'}); tune with tools/trace/p9/aimtune.mjs --kind ${kind}`);
  const shot = entry.dur ? { tick: entry.fire, lbutton: 1, duration: entry.dur } : { tick: entry.fire, key: 'm' };
  return { ticks: 1500, events: [shot, ...entry.aim.map(([tick, dx, dy]) => ({ tick, dx, dy, duration: 6 }))] };
};
const CH53_RUL09_AIM = {
  1: [{ tick: 160, key: 'm' }, ...CH53_AIM[1].aim.map(([tick, dx, dy]) => ({ tick, dx, dy, duration: 6 })), { tick: 975, lbutton: 1, duration: 150 }, ...[[949,-291,11],[955,-5,11],[961,-2,11],[967,2,11],[973,0,11],[979,1,11],[985,1,11],[991,1,11],[997,2,11],[1003,0,11],[1009,1,11],[1015,1,12],[1021,1,12],[1027,2,12],[1033,0,12],[1039,1,12],[1045,1,12],[1051,2,12],[1057,-1,12],[1063,1,12],[1069,2,12],[1075,0,12],[1081,1,12],[1087,1,12],[1093,2,12],[1099,0,13],[1105,1,13],[1111,1,13],[1117,2,13],[1123,0,13],[1129,1,13],[1135,1,13],[1141,2,13],[1147,0,13]].map(([tick, dx, dy]) => ({ tick, dx, dy, duration: 6 }))],
  2: [{ tick: 450, key: 'm' }, ...CH53_AIM[2].aim.map(([tick, dx, dy]) => ({ tick, dx, dy, duration: 6 })), { tick: 985, lbutton: 1, duration: 150 }, ...[[949,-319,13],[955,-319,12],[961,-239,12],[967,10,12],[973,6,12],[979,5,12],[985,5,12],[991,5,12],[997,5,12],[1003,5,12],[1009,5,12],[1015,5,12],[1021,5,12],[1027,5,11],[1033,6,11],[1039,5,11],[1045,5,11],[1051,5,11],[1057,5,11],[1063,5,10],[1069,6,10],[1075,5,10],[1081,5,10],[1087,5,10],[1093,5,9],[1099,6,9],[1105,5,9],[1111,5,9],[1117,5,9],[1123,6,9],[1129,5,9],[1135,5,8],[1141,5,8],[1147,6,8]].map(([tick, dx, dy]) => ({ tick, dx, dy, duration: 6 }))],
  3: [{ tick: 160, key: 'm' }, ...CH53_AIM[3].aim.map(([tick, dx, dy]) => ({ tick, dx, dy, duration: 6 })), { tick: 985, lbutton: 1, duration: 150 }, ...[[949,319,25],[955,319,25],[961,285,25],[967,8,25],[973,-9,25],[979,-8,25],[985,-9,25],[991,-8,25],[997,-9,25],[1003,-8,25],[1009,-9,25],[1015,-9,25],[1021,-8,26],[1027,-9,26],[1033,-9,26],[1039,-8,26],[1045,-9,26],[1051,-9,26],[1057,-9,26],[1063,-9,26],[1069,-9,26],[1075,-9,26],[1081,-9,26],[1087,-9,26],[1093,-9,27],[1099,-9,27],[1105,-9,27],[1111,-9,27],[1117,-9,27],[1123,-10,27],[1129,-9,26],[1135,-9,26],[1141,-9,26],[1147,-10,26]].map(([tick, dx, dy]) => ({ tick, dx, dy, duration: 6 }))],
};
const ch53Rul09Input = (seed, entry = CH53_RUL09_AIM[seed]) => {
  if (!entry) throw new Error(`ch53-rul09: no CH53_RUL09_AIM entry for seed ${seed} (have ${Object.keys(CH53_RUL09_AIM).join(',') || 'none'}); tune with tools/trace/p9/aimtune.mjs --kind ch53 / --kind soldier --scenario ch53-rul09`);
  return { ticks: 1500, events: entry };
};
// R4 (RUL-12, RUL-13) crate-ring: one shot at a falling crate during the level-end countdown. No crate tracker exists, so every seed throws until CRATE_AIM is tuned.
const CRATE_FIRE = 100;   // placeholder: first crate shot tick, set from an ours run (the countdown is 150 ticks: game.c:768, restarted by a pickup: game.c:262)
// BLOCKED: on ours the C130 is 15000+ units from the arming box (|x|,|z| < 5000, ai.c) until after tick ~150, and the level-end countdown (ENEMY 0 from tick 1, game.c:775) ends the level at tick ~151 (ENEMY jumps to the next level), before any crate exists. A crate shot cannot land before 250 without a text change (e.g. a troop that keeps ENEMY above 0).
const CRATE_AIM = {};
export const crateInput = (seed, aim = CRATE_AIM[seed]) => {
  if (!aim) throw new Error(`crate-ring: no CRATE_AIM table for seed ${seed} (have ${Object.keys(CRATE_AIM).join(',') || 'none'}); tune with tools/trace/p9/aimtune.mjs --kind crate --scenario crate-ring`);
  return { ticks: 450, events: [{ tick: CRATE_FIRE, lbutton: 1, duration: 6 }, ...aim.map(([tick, dx, dy]) => ({ tick, dx, dy, duration: 6 }))] };
};
// input may be a function of the seed (the aim follows the seed's tank path)
export const inputFor = (sc, seed) => (typeof sc.input === 'function' ? sc.input(seed) : sc.input);
const CAP_HIT_EVENTS = [{ tick: 480, dx: 319, dy: -15, duration: 1 }, { tick: 481, dx: 319, dy: 0, duration: 1 }, { tick: 482, dx: 319, dy: -15, duration: 1 }, { tick: 483, dx: 319, dy: 1, duration: 1 }, { tick: 484, dx: 319, dy: -15, duration: 1 }, { tick: 485, dx: 319, dy: 2, duration: 1 }, { tick: 486, dx: 319, dy: -15, duration: 1 }, { tick: 487, dx: 319, dy: 2, duration: 1 }, { tick: 488, dx: 319, dy: -14, duration: 1 }, { tick: 489, dx: 319, dy: 2, duration: 1 }, { tick: 490, dx: 319, dy: -13, duration: 1 }, { tick: 491, dx: 319, dy: 2, duration: 1 }, { tick: 492, dx: 319, dy: -12, duration: 1 }, { tick: 493, dx: 167, dy: 2, duration: 1 }, { tick: 494, dx: 10, dy: -11, duration: 1 }, { tick: 495, dx: 10, dy: 2, duration: 1 }, { tick: 496, dx: 10, dy: -10, duration: 1 }, { tick: 497, dx: 11, dy: 2, duration: 1 }, { tick: 498, dx: 12, dy: -10, duration: 1 }, { tick: 499, dx: 12, dy: 3, duration: 1 }, { tick: 500, dx: 12, dy: -10, duration: 1 }, { tick: 501, dx: 13, dy: 4, duration: 1 }, { tick: 502, dx: 13, dy: -10, duration: 1 }, { tick: 503, dx: 12, dy: 5, duration: 1 }, { tick: 504, dx: 14, dy: -10, duration: 1 }, { tick: 505, dx: 13, dy: 6, duration: 1 }, { tick: 506, dx: 13, dy: -10, duration: 1 }, { tick: 507, dx: 13, dy: 6, duration: 1 }, { tick: 508, dx: 13, dy: -9, duration: 1 }, { tick: 509, dx: 13, dy: 6, duration: 1 }, { tick: 510, dx: 12, dy: -8, duration: 1 }, { tick: 510, lbutton: 1, duration: 1 }, { tick: 511, dx: 13, dy: 6, duration: 1 }, { tick: 511, lbutton: 1, duration: 1 }, { tick: 512, dx: 12, dy: -7, duration: 1 }, { tick: 512, lbutton: 1, duration: 1 }, { tick: 513, dx: 11, dy: 6, duration: 1 }, { tick: 513, lbutton: 1, duration: 1 }, { tick: 514, dx: 11, dy: -7, duration: 1 }, { tick: 514, lbutton: 1, duration: 1 }, { tick: 515, dx: 11, dy: 7, duration: 1 }, { tick: 515, lbutton: 1, duration: 1 }, { tick: 516, dx: 10, dy: -7, duration: 1 }, { tick: 516, lbutton: 1, duration: 1 }, { tick: 517, dx: 10, dy: 8, duration: 1 }, { tick: 517, lbutton: 1, duration: 1 }, { tick: 518, dx: 9, dy: -7, duration: 1 }, { tick: 518, lbutton: 1, duration: 1 }, { tick: 519, dx: 8, dy: 8, duration: 1 }, { tick: 519, lbutton: 1, duration: 1 }, { tick: 520, dx: 7, dy: -6, duration: 1 }, { tick: 520, lbutton: 1, duration: 1 }, { tick: 521, dx: 6, dy: 8, duration: 1 }, { tick: 521, lbutton: 1, duration: 1 }, { tick: 522, dx: 5, dy: -5, duration: 1 }, { tick: 522, lbutton: 1, duration: 1 }, { tick: 523, dx: 2, dy: 8, duration: 1 }, { tick: 523, lbutton: 1, duration: 1 }, { tick: 524, dx: -2, dy: -5, duration: 1 }, { tick: 524, lbutton: 1, duration: 1 }];

const RUL13_AIM_EVENTS = [{ tick: 162, dx: 319, dy: -23, duration: 6 }, { tick: 168, dx: 231, dy: -24, duration: 6 }, { tick: 174, dx: 15, dy: -24, duration: 6 }, { tick: 180, dx: 11, dy: -25, duration: 6 }, { tick: 186, dx: 12, dy: -26, duration: 6 }, { tick: 192, dx: 12, dy: -26, duration: 6 }, { tick: 198, dx: 12, dy: -27, duration: 6 }, { tick: 204, dx: 12, dy: -28, duration: 6 }, { tick: 210, dx: 13, dy: -29, duration: 6 }, { tick: 216, dx: 14, dy: -29, duration: 6 }, { tick: 222, dx: 14, dy: -30, duration: 6 }, { tick: 228, dx: 14, dy: -31, duration: 6 }, { tick: 234, dx: 14, dy: -32, duration: 6 }, { tick: 240, dx: 15, dy: -33, duration: 6 }, { tick: 246, dx: 16, dy: -34, duration: 6 }, { tick: 252, dx: 16, dy: -35, duration: 6 }, { tick: 258, dx: 17, dy: -37, duration: 6 }, { tick: 264, dx: 17, dy: -38, duration: 6 }, { tick: 270, dx: 18, dy: -39, duration: 6 }, { tick: 276, dx: 18, dy: -41, duration: 6 }, { tick: 282, dx: 20, dy: -43, duration: 6 }, { tick: 288, dx: 20, dy: -45, duration: 6 }, { tick: 294, dx: 21, dy: -46, duration: 6 }, { tick: 300, dx: 22, dy: -49, duration: 6 }, { tick: 306, dx: 23, dy: -51, duration: 6 }, { tick: 312, dx: 24, dy: -54, duration: 6 }, { tick: 318, dx: 26, dy: -57, duration: 6 }, { tick: 324, dx: 27, dy: -60, duration: 6 }, { tick: 330, dx: 29, dy: -63, duration: 6 }, { tick: 336, dx: 30, dy: -67, duration: 6 }, { tick: 342, dx: 33, dy: -72, duration: 6 }, { tick: 348, dx: 35, dy: -77, duration: 6 }, { tick: 354, dx: 38, dy: -80, duration: 6 }, { tick: 360, dx: 41, dy: -80, duration: 6 }, { tick: 366, dx: 45, dy: -80, duration: 6 }, { tick: 372, dx: 49, dy: -80, duration: 6 }, { tick: 378, dx: 55, dy: -80, duration: 6 }, { tick: 384, dx: 62, dy: -80, duration: 6 }, { tick: 390, dx: 70, dy: -80, duration: 6 }, { tick: 396, dx: 82, dy: -80, duration: 6 }, { tick: 402, dx: 97, dy: -80, duration: 6 }, { tick: 408, dx: 118, dy: -80, duration: 6 }, { tick: 414, dx: 145, dy: -80, duration: 6 }, { tick: 420, dx: 177, dy: -80, duration: 6 }, { tick: 426, dx: 198, dy: -80, duration: 6 }, { tick: 432, dx: 181, dy: -80, duration: 6 }, { tick: 438, dx: 138, dy: -80, duration: 6 }, { tick: 444, dx: 94, dy: -80, duration: 6 }, { tick: 450, dx: 54, dy: -80, duration: 6 }, { tick: 456, dx: -26, dy: -80, duration: 6 }, { tick: 458, key: 'm' }, { tick: 459, dx: 319, dy: 0, duration: 13 }, { tick: 472, dx: 221, dy: 0, duration: 1 }, { tick: 473, dx: -12, dy: 0, duration: 1 }, { tick: 474, dx: -3, dy: 0, duration: 1 }, { tick: 475, dx: -1, dy: 0, duration: 2 }, { tick: 477, dx: 1, dy: 0, duration: 1 }, { tick: 478, dx: -1, dy: 0, duration: 1 }, { tick: 479, dx: 1, dy: 0, duration: 1 }];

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
  // WPN scenarios (PLAN-FIDELITY-12 R1, R3). Ours-only runs: scripts/trace/run-ours.mjs. Cursor fixed at the centre (dx 0, dy 0), no aim table.
  // wpn-cannon: a tank that does not fire (no Aggression line). Space at 20 selects the cannon, lbutton held 30..149 (120 ticks, shells every ~30).
  'wpn-cannon': { name: 'wpn-cannon', noDefault: true, levelNo: 81, kind: 'tank', ticks: 300, text: `${head(false)}Object TANK\r\nDelay 1\r\nEnd\r\n`, input: { ticks: 300, events: [{ tick: 1, dx: 0, dy: 40, duration: 300 }, { tick: 20, key: ' ' }, { tick: 30, lbutton: 1, duration: 120 }] } },
  // wpn-cannon-sold: cannon into the squad-long soldier group (C130 drops 6 troops, seed 1 landed at t600 around 0x168 (-3822,104,-2665)). Space at 20, aim 583..725, lbutton 600..719.
  'wpn-cannon-sold': { name: 'wpn-cannon-sold', noDefault: true, levelNo: 92, kind: 'soldier', ticks: 1500, text: `${head(true)}Object C130\r\ntroops1 6\r\npasses 1\r\nDelay 1\r\nEnd\r\n`, input: { ticks: 1500, events: [{ tick: 20, key: ' ' }, { tick: 583, dx: 319, dy: 43, duration: 12 }, { tick: 595, dx: 167, dy: 43, duration: 1 }, { tick: 596, dx: 0, dy: 43, duration: 130 }, { tick: 600, lbutton: 1, duration: 120 }] } },
  // wpn-cycle: Space presses at 20, 50 .. 200 (7 presses), a 5-tick burst 5 ticks after each press. Cannon is empty (Ammo 400 0 10 0), so the counter that drops shows the weapon.
  'wpn-cycle': { name: 'wpn-cycle', noDefault: true, levelNo: 80, kind: 'tank', ticks: 260, text: `Ammo 400 0 10 0\r\nDaytime\r\nObject TANK\r\nDelay 1\r\nEnd\r\n`, input: { ticks: 260, events: [20, 50, 80, 110, 140, 170, 200].flatMap((t) => [{ tick: t, key: ' ' }, { tick: t + 5, lbutton: 1, duration: 5 }]) } },
  // wpn-noammo: the same cycle input on a level with NO Ammo line (ours loads 0 0 0 0, the original default is unknown: spec/re gap)
  'wpn-noammo': { name: 'wpn-noammo', noDefault: true, levelNo: 79, kind: 'tank', ticks: 260, text: `Daytime\r\nObject TANK\r\nDelay 1\r\nEnd\r\n`, input: { ticks: 260, events: [20, 50, 80, 110, 140, 170, 200].flatMap((t) => [{ tick: t, key: ' ' }, { tick: t + 5, lbutton: 1, duration: 5 }]) } },
  // wpn-empty-clip: drain pistol clip 15 -> 0 (15 bursts), then Space cycles pistol (2) -> cannon (1) -> gun (0) (bullets == 0 && clip == 0).
  'wpn-empty-clip': { name: 'wpn-empty-clip', noDefault: true, levelNo: 74, kind: 'tank', ticks: 180, text: `Daytime\r\nObject TANK\r\nDelay 1\r\nEnd\r\n`, input: { ticks: 180, events: [...Array.from({ length: 15 }, (_, i) => ({ tick: 10 + i * 8, lbutton: 1, duration: 4 })), ...[135, 150, 165].flatMap((t) => [{ tick: t, key: ' ' }, { tick: t + 5, lbutton: 1, duration: 4 }])] } },
  // wpn-cap: missiles at cap-1 (19 of 20); a C130 drops 4 missile crates (+2 each, capped at 20). Delayed TANK keeps ENEMY > 0 so countdown never ends the level early.
  'wpn-cap': { name: 'wpn-cap', noDefault: true, levelNo: 78, kind: 'c130', ticks: 600, text: `Ammo 499 19 19 19\r\nDaytime\r\nObject TANK\r\nDelay 9000\r\nObject C130\r\nmdrop 4\r\npasses 1\r\nDelay 1\r\nEnd\r\n`, input: { ticks: 600, events: CAP_HIT_EVENTS } },

  // PLAN-FIDELITY-12 R2 / R6 (WINE-A): ours-side inputs; noDefault, so they run on the original only when named in SCENARIO.
  // pause: 'p' at 200 pauses (game_step returns early, tick holds; the original records nothing meanwhile). hold: ours resumes at tick 300
  // (100 held rows); the original waits 3 s wall-clock (probe.c INPUT_HOLD) and resumes at tick 200. No shots: the original cannot fire while paused.
  pause: { name: 'pause', noDefault: true, levelNo: 81, kind: 'tank', ticks: 400, text: `${head(false)}Object TANK\r\nDelay 1\r\nEnd\r\n`, input: { ticks: 400, events: [{ tick: 200, key: 'p', hold: 100 }] } },
  // wpn-missile: missile presses at 100, 140, 200 (Ammo missiles 10 -> 7). Two rails: a press at 180 is refused while both launched missiles are still in flight (ours: missile 218 frees at 190), so the third press waits to 200. Level text = tank-shot (identical).
  'wpn-missile': { name: 'wpn-missile', noDefault: true, levelNo: 81, kind: 'tank', ticks: 300, text: `${head(false)}Object TANK\r\nDelay 1\r\nEnd\r\n`, input: { ticks: 300, events: [{ tick: 100, key: 'm' }, { tick: 140, key: 'm' }, { tick: 200, key: 'm' }] } },

  // wpn-missile-sold (WPN-17): two missile presses at the squad drop (seed 1: 0x168 at t600 (-3822,104,-2665), 0x169 at t640 (-3263,104,-1633)); level text = squad-long (identical).
  'wpn-missile-sold': { name: 'wpn-missile-sold', noDefault: true, levelNo: 92, kind: 'soldier', ticks: 1500, text: `${head(true)}Object C130\r\ntroops1 6\r\npasses 1\r\nDelay 1\r\nEnd\r\n`, input: { ticks: 1500, events: [{ tick: 583, dx: 319, dy: 44, duration: 12 }, { tick: 595, dx: 167, dy: 44, duration: 1 }, { tick: 596, dx: 0, dy: 44, duration: 30 }, { tick: 600, key: 'm' }, { tick: 630, dx: -288, dy: 56, duration: 1 }, { tick: 631, dx: 0, dy: 56, duration: 20 }, { tick: 640, key: 'm' }] } },
  // wpn-missile-jet: level text = jet-long (identical); input per seed from jetInput (throws until a seed has a JET_AIM table)
  'wpn-missile-jet': { name: 'wpn-missile-jet', noDefault: true, levelNo: 89, kind: 'jet', ticks: 1500, text: `${head(true)}Object JET\r\nDelay 1\r\nEnd\r\n`, input: jetInput },
  // R4 (RUL-12) crate-ring: two C130s (both Delay 1), mdrop 4 each = 8 missile crates in one ring key (ring of 4, the 5th..8th overwrite the oldest).
  // Delayed TANK keeps ENEMY > 0 across all 450 ticks so all 8 drops + pickups complete cleanly. Comparer: tools/trace/p9/rul12b.mjs.
  'crate-ring': { name: 'crate-ring', noDefault: true, levelNo: 77, kind: 'c130', ticks: 450, text: `Ammo 400 5 10 0\r\nDaytime\r\nObject TANK\r\nDelay 9000\r\nObject C130\r\nmdrop 4\r\npasses 1\r\nDelay 1\r\nObjectInc\r\nmdrop 4\r\npasses 1\r\nDelay 1\r\nEnd\r\n`, input: { ticks: 450, events: [] } },
  // R7 (AI-23) cobra-down: cobra text (identical to 'cobra', level 91). Comparer: tools/trace/p9/ai23.mjs --scenario cobra-down (states 2 -> 0xD -> 0xE, fall tail, hit tick). Needs COBRA_AIM.
  'cobra-down': { name: 'cobra-down', noDefault: true, levelNo: 91, kind: 'cobra', ticks: 1500, text: `${head(true)}Object COBRA\r\nDelay 1\r\nEnd\r\n`, input: heliInput('cobra', COBRA_AIM) },
  // R7 (AI-23, RUL-09) ch53-down: ch53 text (identical to 'ch53', level 90). Must kill a CH53 in flight: rul09.mjs item 2 (ENEMY -6 on the same tick). Needs CH53_AIM.
  'ch53-down': { name: 'ch53-down', noDefault: true, levelNo: 90, kind: 'ch53', ticks: 1500, text: `${head(true)}Object CH53\r\nDelay 1\r\nEnd\r\n`, input: heliInput('ch53', CH53_AIM) },
  // RUL-09 combined: CH53 #1 (Delay 1) killed in flight (-6 ENEMY), CH53 #2 (Delay 400) drops 6 soldiers and a released soldier is killed (-1 ENEMY). Needs CH53_RUL09_AIM.
  'ch53-rul09': { name: 'ch53-rul09', noDefault: true, levelNo: 73, kind: 'ch53', ticks: 1500, text: `${head(true)}Object CH53\r\nDelay 1\r\nObjectInc\r\nDelay 400\r\nEnd\r\n`, input: ch53Rul09Input },
  // T2 (LVL-23 part 1) c130-alt: alternate flag, drops, far lane, troops on two planes; plane 1 (Object) spawns at tick 300, plane 2 (ObjectInc, far) at tick 1 (the text must end with Delay 1). No input.
  // Comparer: T1 compare (levels), positions for drops / far must be compared there (diffProperties has no drop or far position check yet). 2400 ticks covers both passes.
  'c130-alt': { name: 'c130-alt', noDefault: true, levelNo: 76, kind: 'c130', ticks: 2400, text: `${head(false)}Object C130\r\nalternate\r\npasses 2\r\ntroops1 2\r\ntroops2 2\r\nhdrop 1\r\nadrop 1\r\npdrop 1\r\nmdrop 1\r\nDelay 300\r\nObjectInc\r\nfar\r\npasses 1\r\ntroops1 3\r\nmdrop 2\r\nDelay 1\r\nEnd\r\n` },
  // R4 (RUL-13) rul13: C130 drops 4 missile crates while JET (Delay 158) keeps ENEMY > 0; missile at t=458 kills JET at t=517 (countdown 149 -> 143), then wpn-cap crate hit at t=524 resets countdown to 150 (149 post-step).
  // Comparer: tools/trace/p9/rul12b.mjs --scenario rul13 --mode item3.
  rul13: { name: 'rul13', noDefault: true, levelNo: 75, kind: 'c130', ticks: 550, text: `${head(false)}Object C130\r\nmdrop 4\r\npasses 1\r\nDelay 1\r\nObject JET\r\nDelay 158\r\nEnd\r\n`, input: { ticks: 550, events: [...RUL13_AIM_EVENTS, ...CAP_HIT_EVENTS] } },
};
