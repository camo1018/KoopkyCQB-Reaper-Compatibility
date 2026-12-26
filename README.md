# Koopky CQB Reaper Compatibility

Keeps a Clear, Garrison, or Attack order in charge of movement when REAPER Improved AI is also loaded. Requires Koopky CQB and REAPER Improved AI.

Use this addon instead of Koopky CQB CRX Compatibility. The two AI mods are not meant to be loaded together, and each compatibility patch only wraps one of them.

## What it changes

While a Clear, a Garrison, or an Attack is running, Reaper's combat changes are held off for that squad. They are put back when that order is finished or cancelled. A restart that keeps the same order does not put them back. Advance, Bound, and Take cover all pause Reaper for the whole waypoint, including the fight at the point, because Reaper's cover search would leave the push. During a Take cover push, or a walk back to the point, Reaper's combat move is cancelled as well. Until the cover path is ready, and on the last step onto the spot, that soldier combat-moves with the rifle up. The sprint after the path is ready still cancels Reaper's combat move. The bounding pair keeps Koopky's sprint. Reaper does not turn that run into a look at the target and a sideways step. A take cover jog still fires: that shot is Koopky's, and the rifle-up check lets it through. Once the squad is at the point, the route lock is cleared so the attack can shoot from there. Reaper's other changes stay off. On an Attack, Reaper can still aim and fire when attack engage is not holding that man. While engage is holding him, Koopky owns the look, the rifle, and the shot. A finished clear puts Reaper back, and a garrison or attack that follows pauses it again when that order starts.

Held off for that order:

- The cover split that makes most of the squad stand, wait, and search cover where they already are
- Building-cover pulls, cover spacing, and the stance and run overrides on a combat move
- Reload-cover and the sidestep when a shot is blocked
- The door queue, and scheduling a door to shut behind them
- Grenade limits, medic hold-back, and smoke. Koopky still keeps the normal medic action off while the order is running
- The investigation split
- Reaper's threatened recognition override. The order keeps Koopky's recognition, including Sharp combat
- The bolt-action perception write. Reaper can still set that soldier's skill. The order puts Koopky's recognition back after that check
- The building launcher switch, including the empty-launcher switch back, while Take cover still owns the route
- The high attack that would take a locked Take cover walk
- The look cancel when a move starts
- The 150-second cover timeout
- The morale fire rate. It is applied again when the order ends
- A wedge formation. Single file is used for the order, and the wedge is restored afterward

An in-progress Reaper cover move is cancelled once when the order starts, so the squad is not left in that bound. Koopky still owns the route, the posts, and the doors. Soldiers still aim and fire. Cancelling the order puts the wedge and the morale fire rate back. Reaper then issues its own moves again.

These Reaper pieces stay on, because turning them off breaks boarding or there is nothing saved to put back:

- Boarding and dismount fixes, including the helicopter navmesh rebuild
- The stuck-door toggle, which only runs when a move is already stuck
- The reset that runs when a new player command is issued
- The one-time infantry target score
- Shooting a close visible enemy instead of standing and watching a threat sector

The log lines are `KKREAPER: Paused Reaper Improved AI` and `KKREAPER: Restored Reaper Improved AI`.
