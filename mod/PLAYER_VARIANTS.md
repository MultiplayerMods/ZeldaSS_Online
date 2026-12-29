# Optional player models and voices

Use the 1.0.1 game build identified in mod.json. In the in-game Hub open **Synchronization** and set **Play as Linkle** before loading a save. Leave it off for Link. The next player setup reads the switch. For a Link host and Linkle guests, the host leaves it off and guests enable it. A reconnect or a change of room owner does not reassign a character.

## Build the optional pack

Use the [offline pack builder](tools/dual_pack/README.md) with an unmodified 1.0.1 RomFS, the Linkle HW ZIP and the Version2 voice file. On Windows, double-click `Build.cmd` in that folder. It produces the DualLink and DualVoice overlays for the loader below.

## Asset contract

No asset files are included. The existing Linkle and Female Voice Mod replacements need to be prepared as a dual pack that preserves the original resources. Install the same pack on every machine that should display the alternate character. The original single-character replacements overwrite Link and cannot serve as a dual pack.

* Keep Alink in the object pack and add Flink alongside it. Keep PLSiren in the Silent Realm stages and add FLSiren. Each contains g3d/model.brres with the corresponding native model names. FHook optionally supplies the guest's clawshot. The normal equipment bank remains available.
* The local player keeps the stock resource when an alternate archive is absent. The receiver resolves each transmitted archive independently. The renderer still requires exact matrix, node and material counts. A stock-only receiver cannot render an incompatible skeleton, even if the part name is identical.
* An optional Sound/WZSound.brsar with the DoubleLink 7962-entry layout enables voice routing. The original local range is 532–1031, the alternate local range 6466–6965, and the remote one-shot ranges 6966–7463 and 7464–7961. The last two local lines never go over the network. Keep the stock audio archive for stock audio. The layout check uses the table size, so avoid unrelated replacements with the same count.
* When migrating from DoubleLink 1.4, keep only the DualLink and DualVoice **romfs** trees. Disable GuestLinkle and remove the old ExeFS patches from the active mod set. Use `Update-UI.cmd` to merge the additional interface archives into DualLink. Install the matching module before activating the new archives.

## Local interface

**Play as Linkle** also selects the local map marker, clawshot icons on the item wheel and save screen, US English dialogue and Simplified Chinese dialogue. Icons follow the next draw. Text changes the next time a string is requested, so close and reopen an active prompt. Player names, existing save thumbnails and cinematics are left alone. The game language determines dialogue independently of the Hub language. No interface data crosses the network.

The builder pairs eight TPL images in five Layout archives. In a tagged `DLT1` TPL, index 0 stays stock and index 1 contains the alternate image. The native loader owns both images. The draw hook changes the temporary texture object, including its dimensions. For text the builder appends only changed strings to TXT2. A final LNK2 section holds big-endian triples of row ID, original offset and alternate offset. The native parser processes both sets of strings before the loader selects rows. This preserves labels and event flow. Untagged resources keep their normal behavior. The module reserves 2 MiB more for file loading and 1 MiB more for layout resources on this build.

## Network and rendering

The protocol 2 pose layout is unchanged. Short archive names leave room for an optional tag at byte 16 followed by a little-endian value at byte 20. VLS1 carries an action and a rolling sequence, HND1 the two hand shapes, and SGR1 a shield level. Old packets without tags are accepted. Receivers range-check values and use local textures and audio. Voice delivery is best-effort, with a short repeat window and per-peer duplicate filtering. It is not spatial audio.

## Tests

From the repository root with ModRelay checked out next to it, compile each test separately with a C++20 compiler. For example, in a POSIX shell

```sh
set -e
for test in mod/tests/*.cpp; do
  c++ -std=c++20 -O2 -Wall -Wextra -Werror -I../ModRelay/include -Imod/source/program "$test" -o /tmp/ss-test
  /tmp/ss-test
done
```

For a two-client check use identical packs, enter the same room and compare both perspectives. Test a crawl from entry to exit, stopping mid-tunnel, then change rooms. Check normal and trial outfits, repeated sword swings, hand shapes, and all three tiers of each upgradeable shield. At 4K, pause halfway down the enemy checklist, scroll to the end and back using both the stick and D-pad, then close with B.

For an interface check, use a save with clawshots. Toggle at file select and check the small icon. Check the map marker, then hover over the item again. In US English expect Clawshots or Hookbows. In Simplified Chinese expect 爪索 or 钩弩. Switch back, reload the save and repeat after changing areas. Repeat without interface archives to verify stock UI fallback.
