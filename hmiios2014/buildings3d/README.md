# 3D building footprints

`buildings.geojson` holds the building polygons extruded in the 3D terrain view. They come from the
[OpenFreeMap](https://openfreemap.org) planet vector tiles (snapshot `20261227_080001_pt`, zoom 14, `building`
layer) for latitude 1.182084 to 1.507069 and longitude 103.594206 to 104.125989. Pieces cut at tile edges are
rejoined and coordinates are rounded to six decimals.

Each WGS84 `Polygon` has `render_height` and, where set, `render_min_height` (metres) and `hide_3d` (an outline
replaced by building parts, so it is not extruded). Most heights are estimates: about two thirds are the 5 m
default.

Attribution: OpenFreeMap © OpenMapTiles, data from
[OpenStreetMap](https://www.openstreetmap.org/copyright), available under the
[Open Database License](https://opendatacommons.org/licenses/odbl/); see [LICENSE](LICENSE).
