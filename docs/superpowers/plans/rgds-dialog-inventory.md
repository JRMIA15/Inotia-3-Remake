# Gameplay and UI regression plan

Approved design for RG DS and Android

- Restore party identity before stat calculation. Check HP and damage across save and load.
- Read quest reward ranges and class masks. Keep all 40 bag slots unlocked and preserve old items.
- Use two-line notices above the world. Ease dialogue transitions over 180 ms and follow speakers.
- Finish movement without input when no text or choice is pending. Test NPC interactions.
- Fade damage across modes, ground drops, reduce ranged basic visuals and block moving attacks.
- Use six pause tabs and explicit active skill binding by slot on both pages.
- Validate the source and local game data. Run native_check and ARM64 build after approval.
