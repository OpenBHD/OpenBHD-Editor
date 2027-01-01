# Waypoints

Open **Scene** and choose **Waypoints**. Select a vehicle first to start with its route and serial number. The map shows numbered routes in blue. The selected route is gold. Arrowheads show travel direction. **Route lines** in the Scene menu toggles paths in the editor. Top view and the minimap show all routes. In 3D, select a waypoint or assigned unit to see its route.

![Route 22 with a timed stop selected](waypoints.webp)

## Draw a route

1. Select **Route** and type a number from 1 to 124. Press Enter. Pick an empty route to start a new path.
2. Choose **Add** or press Insert. Click the map once for each waypoint, up to 32 per route. Press Esc to finish. Scroll to zoom and drag with the middle button to pan.
3. Choose a point on the map or in the list. The up and down keys visit points in order. Use **Focus** or F to center the point. **Fit** frames the route.
4. Choose **Move** and click the new position. The point keeps its height above the ground. Use the radius field to set arrival distance in metres. Click the button below it to switch between stopping at the last point and looping.
5. Press Esc to return to the scene. Select the actor and set its route and first waypoint in the inspector. Check any route assignments in **Mission** and **Events**. A path alone does not start a vehicle.

Use Ctrl+Z and Ctrl+Y to undo and redo. After deleting a point, review events and scripts that refer to its number. The editor preserves the other numbers to avoid redirecting existing triggers.

## Control speed on arrival

Select the waypoint. Under **On arrival**, choose **Single actor** or **Group**. Click the target on the map or enter its serial number or group ID. The trigger watches this target, so it needs to travel through the selected point.

| Order | Result |
| --- | --- |
| Set speed | Issue a speed in km/h when the target reaches the point. |
| Hold | Issue a stop. A later order is needed to move again. |
| Wait and resume | Stop, wait 1 to 511 seconds, then issue the resume speed. |

Click **Add arrival event** or **Add wait and resume events**. These are one-time mission events, even on a looping route. Undo reverses a timed pair together. Use the event numbers shown at the bottom to review orders under **Mission** and **Events**. An existing speed order for the same target and point can block a duplicate.

Group arrival fires when the first member reaches the point in OpenBHD. Movement depends on the vehicle and existing mission scripts. Some actor types have no native route simulation yet. Check the result in a playtest. Classic behavior still needs separate verification.

## MCP

With the `route` tool family enabled, call `route_inspect` without arguments to list used routes. Pass `{"route":4}` for ordered points. Use the returned object index for edits.

- `route_settings` takes `index`, `radius` and `loop`. The radius belongs to the point and the loop flag applies to the route.
- `route_arrival` takes `index`, `group`, `target`, `speed` and optional `wait` in seconds. For a single actor, set `group` to false and use the actor serial number as `target`. Speed zero means hold. A timed wait needs a positive resume speed.
- Use `marker_place` to append a waypoint. Refresh the route after adding or deleting a marker.
