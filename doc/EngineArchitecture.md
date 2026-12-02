# Engine ownership

LibOpenNFS decodes game files into common car, track, texture, sound and animation
data. OpenNFS owns simulation and presentation. Fixed-point coordinates and
ordered collision records are retained for the versioned physics adapters where
conversion to ordinary floating-point geometry would change the calculation.
Those adapters remain game-specific; the general renderer and menu consume
decoded assets.

`RaceSession` owns the race and orders input, camera timing, controllers, physics,
standings and presentation. `RaceAudio` owns devices and sound sources;
`RaceCameras` owns view selection and transitions. Countdown state stays with the
session because it gates the simulation as well as the display.

Input outlives its observers. Tick callbacks are disconnected before their
owners are destroyed. Audio devices stop before the sources and samples used by
their callbacks are destroyed.

`Track` owns a const imported asset plus runtime entities, textures, spatial
indices and camera splines. `Entity` owns its render model and collision
resources separately. Collision bodies are destroyed before motion states,
shapes and triangle storage. Editable lights and upload fallback dimensions are
runtime state and do not mutate the imported asset.

## Physics and drivers

`VehiclePhysics` provides controls, telemetry, reset and step operations.
`Car` dispatches to Bullet, NFS3 or High Stakes. `PhysicsManager` schedules the
world: interacting vehicles cannot be advanced as unrelated local simulations.
Race setup and registration share `CheckPhysicsCompatibility`; CARP adapters
validate the selected car's parameters. Unsupported combinations use Bullet.

`TrackFollowingDriver` implements `DriverPolicy`, consuming observations and
returning controls without owning a car, renderer or input device. `RacerAgent`
owns road location and recovery. The High Stakes decision policy can be replaced
through `RacerManager::SetHighStakesDecisionPolicy` while retaining its handling
and simulation order. Race rules own official timing and standings separately
from the policies that decide how to drive.

Road tracking follows connected rows and considers heading and height. This
matters at overpasses: selecting the closest road in XZ can jump to another
section and repeatedly trigger recovery. Fallback drivers use lookahead along
the path, curvature-based speed, obstacle braking and bounded reverse recovery.

## Preferences

`UserSettings` groups audio, display and race setup. `Preferences` stores them in
`OpenNFS/settings.json` under LocalAppData on Windows, Application Support on
macOS, or XDG_CONFIG_HOME (falling back to ~/.config) on Linux. It imports the old
menu-music exclusion file. Transmission defaults to automatic. Race settings are
applied when constructing a race; they do not replace a running physics backend.

The menus share assets and theme rules. ImGui supplies debug widgets and pause
subpages; the main menu uses the layout-driven UI. Debug layout is persisted with
the other preferences.
