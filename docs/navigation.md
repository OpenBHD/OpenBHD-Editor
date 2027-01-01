# AI navigation

Open a campaign map or a saved BMS mission, then choose **Tools > Navigation**. Campaign maps use the AIN in your installed game. For a local mission, put the matching AIN beside the BMS with the same filename stem. A mission without an AIN starts with an empty graph.

**Save As** creates a working copy. **Ctrl+S** writes the edited graph beside the mission. The game archives stay unchanged. A navigation file alone does not supply terrain or models. Use an installed campaign base or an editor scene to see them.

![The BH01 navigation graph with node properties, zone tools and links](navigation.webp)

## Inspect a route

Click a node to see its links and properties. Gold marks the selection, green marks the active zone and grey marks other zones. A red connection has no return link. Select **Node focus** to dim the scenery around the selected node. **Human** places a wireframe person at that location if the current scene has an installed human model.

| Control | Action |
| --- | --- |
| Tab | Switch between the top view and orbit camera |
| Wheel | Zoom |
| Middle drag | Pan |
| Right drag | Rotate in orbit mode or pan in top view |
| Double click or F | Centre on a node |
| Shift click | Place a node on the ground |
| Shift Alt click | Move the selected node to the ground under the pointer |
| Ctrl click | Connect the selected node to another node or remove the connection |
| Insert or Delete | Add a node at the centre or remove the selected node |
| Enter or Esc | Apply a field or cancel the edit |
| Ctrl+Z or Ctrl+Y | Undo or redo a graph edit |

Type a node number to jump to it. Node and mission area indices start at zero. Coordinates use metres. The stored radius has a resolution of 1/16 metre. Control and the numbered metadata fields are raw bytes. Preserve the original values unless you have a reason to change them.

## Generate a route

1. Set **Active** to the destination zone, from 0 to 255. **Assign** moves an existing node to that zone. **Isolate** filters the view. **Takedown** toggles the zone's takedown flag.
2. Set **Step m** to the spacing between samples. Start with 4 m outdoors. Choose a smaller step for narrow passages.
3. Choose a generation method.
   - **From seed** expands from the crosshair through connected ground within the chosen reach.
   - **Fill square** samples the square centred on the crosshair. Reach is half the width.
   - **Fill mission area** uses the bounds of **Area #** from the mission's area list. Volumes also restrict the height.
4. Check the route from several angles. Toggle **Entities**, **Wire**, **Collision** and **Links** to inspect obstructions. Adjust individual node heights for elevated walkways.
5. Set **Max m** before linking. **Link by distance** keeps previous links. **Rebuild links** replaces connections across the entire graph, even with a zone isolated. **Fix one-way** adds missing return links where space permits. Review intentional one-way routes before saving.

Generation samples terrain and water and tests segments against the installed building meshes with BMS heading and pitch applied. The collision overlay shows those triangles. It approximates movement and cannot predict every doorway, moving vehicle, stacked floor or scripted obstacle. Test generated paths in game. The editor does not verify that the running client consumes the graph.

The editor accepts NAI2 graphs with 256 zone records and up to 32,767 nodes. Generated links use up to ten neighbors per node. A record can store sixteen. A generation pass covers at most 45 steps from the centre and 512 metres. For larger areas, generate in sections.

## Automation and tests

With MCP enabled, use `navigation_inspect` to page through a graph. Editing sessions can use `navigation_node`, `navigation_generate`, `navigation_fill` and `navigation_graph`. Read back the affected zone before saving the mission. For example, call `navigation_fill` with `{"index":0,"step":4,"zone":3}` and inspect with `{"zone":3,"count":32}`.

Run `sh tests/properties.sh` for deterministic graph, terrain and transform checks. Use `SANITIZE=1 sh tests/properties.sh 1949` to replay one seed with memory and undefined behavior checks. The tests build synthetic scenes and need no retail data.

The [DFBHD AIN Editor format reference](https://github.com/Flvre/DFBHD-AIN-Editor/blob/main/format/ain_format.py) informed the field names and radius units. The native reader and writer preserve unused link slots, opaque high-bit references and zone metadata when round-tripping installed campaign graphs.
