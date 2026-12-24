# Inventory and progression implementation plan

Approved approach B. Preserve original data IDs and existing save layout.

- [ ] Inventory and native_save: separate 64 normal and 16 quest cells, filter expansion IDs 3 and 641, preserve existing options. Check capacity boundaries and migration.
- [ ] QuestManager and GameApp: grant T62 preparation range in T66 atomically. Check Q3 gives one dagger and 50 gold once, then shop investigation converts 34 to 35 for turn-in.
- [ ] World and events: check Carnia exit before warp and after story unlock. Review affected map rendering.
- [ ] GameApp and HUD: reuse original atlas frames for pause, class and recruitment. Check controls and clipping on device.
- [ ] After compile approval, run native_check against BananaOS game_res and build ARM64.
