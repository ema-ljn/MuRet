# mx_config.ini review — mana formula, attacks and live/dead keys

Static review of the lab INI against the GameServer reconstruction
(`DefaultClassInfo.cpp`, `user.cpp`, `ObjAttack.cpp`) and
`INSTALLED_CUSTOM_INI_CENSUS.md`. Unless a live trial is linked,
consumers below are native code paths, not a live trace.

## Character creation

`[Common] Lv01` and `Lv02` set the roster's advertised thresholds,
not server-side creation eligibility. The three compared lab INIs
set both to `1`. In the [live level-one control](06-selection-native-integration.md#level-one-creation-control-original-versus-candidate),
the original and candidate both let the client select either class,
but the GameServer refused MG and created DL. The pinned
`CGPCharacterCreate` checks `Magumsa` only for MG. The
`[ChacterSetting]` keys below tune class coefficients, not unlocks.

## Wizard mana formula (Dark Wizard, class 0)

The formula in `gObjSetCharacter` (`user.cpp:1367`) is real and uses
the configured coefficients:

```
MaxMana = baseMana + (Level - 1) * LevelMana + (Energy - baseEnergy) * EnergyToMana
```

`EnergyToMana` is also added per level up (`user.cpp:3531`).

**Naming trap.** The `[ChacterSetting]` keys do NOT name the field they
feed. For the Dark Wizard (`Zs*`):

| INI key (lab value) | Actual field it sets |
|---|---|
| `ZsStrength = 2.0` | `EnergyToMana` (mana per energy point) |
| `ZsDexterity = 2.0` | `VitalityToLife` |
| `ZsVitality = 2.0` | `LevelMana` (mana per level) |
| `ZsEnergy = 1.0` | `LevelLife` (life per level, **not mana**) |

So the effective wizard coefficients are `EnergyToMana = 2.0` and
`LevelMana = 2.0`, with `baseMana = 60`, `baseEnergy = 30`
(`SetCharacter(0, …)` in `DefaultClassInfo.cpp`). To change mana, edit
`ZsStrength` and `ZsVitality`, **not** `ZsEnergy`.

## Attacks

Damage formulas use the configured `Energy`/`Base` terms as
`damage × (attribute/divisor + base)/100`. Traps:

| Skill | Uses | INI terms (lab) |
|---|---|---|
| 45 Mana Glaive | `WORD(Energy)` | `Skill45Energy=150`, `Skill45Base=200` |
| 46 Starfall | `WORD(Dexterity)`, **not Energy** | `Skill46Energy=150`, `Skill46Base=200` |
| 57/73 shared | `WORD(Strength)` | `Skill47Energy=130`, `Skill47Base=200` (not Impale 47) |
| 74 Fireburst | several terms | `Skill73Strength=140`, `Skill74Energy=140`, `Skill74SLeader=12`, `Skill74Base=200` |
| 44 Cresent Moon Slash | terms | `Skill44Strength=160`, `Skill44Energy=120`, `Skill44Base=200` |
| 66 | terms | `EagleStrength=60`, `EagleEnergy=40`, `EagleBase=110` (not an "Eagle" ID) |

**Inert branch:** `Skill73Energy`/`Skill73Base` (Mana Ray) patch the
block at `0x0045656d/74`, but no selector in the audited switch reaches
that block. In that switch path those two keys are inert; an alternate
indirect entry is still unproven, not declared dead.

Wizard guard: `WizardMagicDefense` reduction =
`Dexterity/GuardFormulaAgility + Energy/GuardFormulaAlle + Extra`;
duration = `Energy/GuardFormulaAlle_Ex + Extra_Ex`
(2000/900/5 and 100/5 in the lab).

## Key classification

## REA verification on the original DLL

Direct inspection of `MyDll_original.dll` (`910966f7…`) with REA
confirms the loader at `0x10003526` performs all **65** config reads:
**45 integer** reads (call target `0x10002a00`) plus **20 float** reads
(call target `0x10004cf0`). Evidence
`ev_f7adbabbc5612b47a3572af5382b2778cada49dfe096fb95f41fee1e178766d7`.

- The 45 integer reads include `Plus/LifeStone`, the Shop
  `Wish/Soul/Maya/LifeStonePrice` prices, and the
  `Skill45/46/47/73/74/44/Eagle` energy/base terms.
- **`Shop/LifeStone` and `Shop/SoulStone` do not appear** in those 45
  reads. They are not queried by this loader.
- The 20 float reads are exactly the 20 `ChacterSetting` keys
  (`Zs/Fs/Gs/Ms/Ss` × `Strength/Dexterity/Vitality/Energy`), confirming
  the mana/life coefficient inputs are actually read.

This independently corroborates the census: `Shop/LifeStone` is ignored
(the formula reads `Plus/LifeStone`, default 5), and `Shop/SoulStone`
has no native query under that exact pair.

## Can they be connected?

- **`Shop/LifeStone=20` — connectable without inventing behavior.**
  The Jewel of Life formula (`Seam_47a490`,
  `gObjItemRandomOption3Up`) already reads `Plus/LifeStone`. The
  correct fix is to put the value in `[Plus] LifeStone=20`, not in
  `[Shop]`. Mapping `Shop/LifeStone` to the formula in the loader
  would also work but is a deliberate deviation to document.
- **`Shop/SoulStone=20` — genuinely dead; do not connect.** There is
  no soul success-rate consumer: item upgrade rates come from
  `Plus10..13Rate`, and `SoulStonePrice` already covers the price.
  Connecting it would invent a feature the original does not have.
- **`Skill73Energy`/`Skill73Base` — inert; connecting changes the
  original.** Skill 73 (Mana Ray) already uses the shared 57/73
  formula with `Skill47Energy`/`Skill47Base` (Strength). Routing 73
  to the unused block at `0x456561` would change Mana Ray's damage
  relative to the original: a deliberate deviation, not fidelity.
  Leave them inert.


**Useful, with a verified consumer:**
- Selection/login: `Lv01`, `Lv02`, `GGLv`, `GGMoney`, `AddPointMoney`.
- Marry: `MarryRequire`, `MarryApply`, `MarryFund`, `WddingGift`,
  `MissYou`, `WedInterval`, `MarryLelv`, `MarryZcount`.
- Gates: `StrongholdStat=1`, `ItemlimitStat=1`, `CityWarStat=0`,
  `AnswerStat=0` (present but disabled by config).
- Chaos Castle: `Stronghold0..6` (six intervals).
- Items: `Itemlevel`, `ItemzyProNo`, `ItemzjProNo`, `WonderRate`,
  `DropItemTime`, `Wish/Soul/Maya/LifeStonePrice`.
- Server: `NOPK`, `MaxOnline`, `LineNumber`, `PkMap`.
- Progression: `VipUpdateLeaderPoint`, `VipUpdatePoint`,
  `UpdateLeaderPoint`, `UpdatePoint`.
- PK: `PKBuy`, `LvlPKProtect`, `LvlPKProtectEx`.
- Guard: all `GuardFormula*`.
- Class coefficients: the 20 `ChacterSetting` keys.
- Skills: the energy/base terms above (except the inert 73 pair).
- `DataBase/MxMuDBAddress` (endpoint), `Plus/LifeStone` (absent,
  default 5), `Plus10..13Rate`.

**Dead, inert, or misleading:**
- `Shop/LifeStone=20`: **ignored.** The formula reads
  `Plus/LifeStone`, which is absent (default 5), not this key.
- `Shop/SoulStone=20`: **0/97 native queries** under that exact pair;
  an indirect consumer is unproven.
- `Skill73Energy`/`Skill73Base`: inert in the switch path (above).
- `MiscSetting/ExtWareHouse=9`: **no cap in F2.** Nine vaults are not
  proven; downstream consumer/range still pending.
- `TwoChange=400`: **signed-byte bug** — becomes `0x90` (−112), and in
  its branch the net adjustment is about −107, **not +400**.
- `Key/RegName`, `RegCode`: excluded (license).

**Config quirks to preserve:** the typos `WddingGift`, `MarryLelv`,
`ChacterSetting` (case-sensitive); first duplicate wins; an empty
section does not apply documented defaults; no range validation on
divisors; float fallbacks truncate (`FsVitality 0.5→0`, `GsStrength`
1.5→1).
