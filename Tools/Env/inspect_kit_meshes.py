"""Looks at kit meshes the stage structures might wear (read-only; nothing is saved).

For each mesh: its stored bounds, triangle count, open (boundary) edges after welding positions - a cut caps a closed
mesh cleanly (EFPLookMesh::IsCuttable's list was picked this way) - and, for decks, where its vertices really are along
each axis and a top-down map of its upward faces (10 cm cells). That is how SM_Modules_plank_04 was found to store
bounds 40% longer than its planks (2026-11-26: fitted by those, a deck drew short of its posts).

  UnrealEditor-Cmd.exe <repo>/FAproject.uproject -run=pythonscript -script="<repo>/Tools/Env/inspect_kit_meshes.py" -unattended -nosplash -nullrhi
Writes Saved/inspect_kit_meshes.log.
"""
import unreal

WP = "/Game/WoodenProps/StaticMeshes/SingleParts/"
CL = "/Game/Cabin_Lake/Meshes/"
MESHES = [
    (CL + "Modules/SM_Modules_plank_04", True),
    (CL + "Modules/SM_Modules_plank_01", True),
    (CL + "Modules/SM_Modules_plank_03", True),
    (WP + "Platform3", True),
    (WP + "Planks1", True),
    (WP + "PillarLog1", False),
    (WP + "PillarLog3", False),
    (WP + "SingleLog1", False),
    (WP + "SquareLog", False),
    (WP + "SquarePillar", False),
    (WP + "Plank2", False),
    (WP + "BridgePlank1", False),
    (WP + "Beam1", False),
    (WP + "Ladder", False),
    (WP + "WoodenPart4", False),
    (CL + "Ladder/SM_Ladder_01", False),
    (CL + "Fence/SM_Fence_01", False),
    (CL + "rocks/SM_rock_01", True),
]
CELL = 10.0
log = open(unreal.Paths.project_saved_dir() + "inspect_kit_meshes.log", "w")


def inspect(path, top_map):
    mesh = unreal.load_asset(path)
    if not mesh:
        log.write("MISSING %s\n" % path)
        return
    desc = mesh.get_static_mesh_description(0)
    box = mesh.get_bounding_box()
    tris = desc.get_triangle_count()
    log.write("\n%s\n  min (%.0f, %.0f, %.0f) max (%.0f, %.0f, %.0f), %d triangles, cpu access %s\n" % (
        path, box.min.x, box.min.y, box.min.z, box.max.x, box.max.y, box.max.z, tris,
        mesh.get_editor_property("allow_cpu_access")))
    weld = {}
    edges = {}
    nx = int((box.max.x - box.min.x) / CELL) + 1
    ny = int((box.max.y - box.min.y) / CELL) + 1
    grid = [[0.0] * nx for _ in range(ny)] if top_map else None
    seen = 0
    tid = 0
    while seen < tris and tid < tris * 4:
        t = unreal.TriangleID(tid)
        tid += 1
        if not desc.is_triangle_valid(t):
            continue
        seen += 1
        ps = [desc.get_vertex_position(desc.get_vertex_instance_vertex(vi)) for vi in desc.get_triangle_vertex_instances(t)]
        keys = []
        for p in ps:
            k = (round(p.x, 1), round(p.y, 1), round(p.z, 1))
            keys.append(weld.setdefault(k, len(weld)))
        for a, b in ((0, 1), (1, 2), (2, 0)):
            e = (min(keys[a], keys[b]), max(keys[a], keys[b]))
            if e[0] != e[1]:
                edges[e] = edges.get(e, 0) + 1
        if not top_map:
            continue
        # upward faces only: the highest one over each cell
        ux, uy, uz = ps[1].x - ps[0].x, ps[1].y - ps[0].y, ps[1].z - ps[0].z
        vx, vy, vz = ps[2].x - ps[0].x, ps[2].y - ps[0].y, ps[2].z - ps[0].z
        nz = ux * vy - uy * vx
        nlen = ((uy * vz - uz * vy) ** 2 + (uz * vx - ux * vz) ** 2 + nz ** 2) ** 0.5
        if nlen < 1e-6 or abs(nz) / nlen < 0.7:
            continue
        x0 = max(0, int((min(p.x for p in ps) - box.min.x) / CELL))
        x1 = min(nx - 1, int((max(p.x for p in ps) - box.min.x) / CELL))
        y0 = max(0, int((min(p.y for p in ps) - box.min.y) / CELL))
        y1 = min(ny - 1, int((max(p.y for p in ps) - box.min.y) / CELL))
        for j in range(y0, y1 + 1):
            for i in range(x0, x1 + 1):
                px = box.min.x + (i + 0.5) * CELL - ps[0].x
                py = box.min.y + (j + 0.5) * CELL - ps[0].y
                den = ux * vy - uy * vx
                s = (px * vy - py * vx) / den
                w = (ux * py - uy * px) / den
                if s >= -0.02 and w >= -0.02 and s + w <= 1.02:
                    z = ps[0].z + s * uz + w * vz
                    grid[j][i] = max(grid[j][i], z - box.min.z + 0.01)
    open_edges = sum(1 for n in edges.values() if n == 1)
    log.write("  %d welded vertices, %d edges, %d open\n" % (len(weld), len(edges), open_edges))
    if top_map:
        # where the vertices are along each axis (10 cm bins): shows stray bits that stretch the bounding box
        for axis, lo, hi in ((0, box.min.x, box.max.x), (1, box.min.y, box.max.y), (2, box.min.z, box.max.z)):
            bins = [0] * (int((hi - lo) / (CELL if axis < 2 else 2.0)) + 1)
            for k in weld:
                bins[int((k[axis] - lo) / (CELL if axis < 2 else 2.0))] += 1
            log.write("  %s from %.0f, vertices per %s: %s\n" % ("xyz"[axis], lo, "10 cm" if axis < 2 else "2 cm", " ".join(str(n) for n in bins)))
        height = box.max.z - box.min.z
        log.write("  top-down, x right (%d cells), y down (%d cells); . none, 1-9 height in ninths of %.0f cm\n" % (nx, ny, height))
        for row in grid:
            log.write("  " + "".join("." if z <= 0.0 else str(min(9, max(1, int(z / height * 9.0 + 0.5)))) for z in row) + "\n")
    log.flush()


for path, top_map in MESHES:
    try:
        inspect(path, top_map)
    except Exception as e:  # keep going: one odd mesh must not hide the rest
        log.write("FAILED %s: %s\n" % (path, e))
log.close()
