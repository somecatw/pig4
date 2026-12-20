"""3ds Max (pymxs). Repack the selected, already flattened square slabs.

Run from Scripting > Run Script. Set the three options below on a test copy.
Choose only floors OR only ceilings per run. Never use this on a material UV
channel. Bake and export with the modified channel before using the new UVs.
"""
from collections import defaultdict

APPLY = False
CHANNEL = 2
VISIBLE = "top"  # "top" for floors, "bottom" for ceilings


def layout(triangles, visible):
    """Return {old_uv: new_uv} for a Z-up box with six independent islands.

    Each corner is ((x, y, z), (u, v)). The layout uses fractions of a 512
    map. The main face gets 432x432, the back 56x56, edges 432x8 each.
    """
    if visible not in ("top", "bottom") or len(triangles) != 12:
        raise ValueError("expected a 12-triangle slab and top/bottom")
    points = [p for tri in triangles for p, uv in tri]
    low = list(map(min, zip(*points)))
    size = [max(axis) - start for axis, start in zip(zip(*points), low)]
    if min(size) <= 0 or abs(size[0] / size[1] - 1) > 0.005 or size[2] > size[0] * 0.03:
        raise ValueError("not a thin square slab")
    front = int(visible == "top")
    result = {}
    planes = defaultdict(list)
    for tri in triangles:
        corners = []
        for p, uv in tri:
            unit = [(x - a) / s for x, a, s in zip(p, low, size)]
            if any(min(q, 1 - q) > 0.0001 for q in unit):
                raise ValueError("not a plain box")
            corners.append(tuple(round(q) for q in unit))
        fixed = [(i, a[0]) for i, a in enumerate(zip(*corners)) if len(set(a)) == 1]
        if len(fixed) != 1 or len(set(corners)) != 3:
            raise ValueError("degenerate or non-planar face")
        axis, side = fixed[0]
        planes[axis, side].append(set(corners))
        for (p, uv), (x, y, z) in zip(tri, corners):
            if axis == 2:
                x = x if side else 1 - x
                if side == front:
                    u, v = 8 + 432 * x, 8 + 432 * y
                else:
                    u, v = 448 + 56 * x, 448 + 56 * y
            else:
                along = y if axis == 0 else x
                if axis == side:
                    along = 1 - along
                u = 8 + 432 * along
                v = 448 + (axis * 2 + side) * 16 + 8 * z
            new = u / 512, v / 512
            if result.setdefault(uv, new) != new:
                raise ValueError("old islands touch or share UV vertices")
    if len(planes) != 6 or len(result) != 24 or len(set(result.values())) != 24:
        raise ValueError("expected six separate four-corner islands")
    for pair in planes.values():
        if len(pair) != 2:
            raise ValueError("expected two triangles per side")
        shared = pair[0] & pair[1]
        if len(shared) != 2 or sum(a != b for a, b in zip(*shared)) != 2:
            raise ValueError("triangles must share a diagonal")
    return result


def inspect_slab(rt, obj):
    from pymxs import byref

    if obj.name.upper().startswith("PH_") or obj.isFrozen or rt.isGroupMember(obj):
        raise ValueError("marker, frozen object or group member")
    if rt.InstanceMgr.GetInstances(obj, byref(rt.Array()))[0] > 1:
        raise ValueError("instanced object")
    tm = obj.objectTransform
    if tm.row3.z <= 0 or abs(tm.row3.z / rt.length(tm.row3) - 1) > 0.00001:
        raise ValueError("local Z must point up")
    mesh = rt.snapshotAsMesh(obj)
    if rt.getNumFaces(mesh) != 12 or not rt.meshop.getMapSupport(mesh, CHANNEL):
        raise ValueError("expected 12 triangles and an existing bake channel")
    triangles = []
    for i in range(1, 13):
        face = rt.getFace(mesh, i)
        tex = rt.meshop.getMapFace(mesh, CHANNEL, i)
        tri = []
        for j in ("x", "y", "z"):
            p = rt.getVert(mesh, int(getattr(face, j)))
            uv = rt.meshop.getMapVert(mesh, CHANNEL, int(getattr(tex, j)))
            tri.append(((p.x, p.y, p.z), (uv.x, uv.y)))
        triangles.append(tri)
    return layout(triangles, VISIBLE)


def apply_layout(rt, obj, mapping):
    modifier = rt.Unwrap_UVW()
    modifier.name = "pig4 slab UV " + VISIBLE
    modifier.setMapChannel(CHANNEL)
    modifier.setApplyToWholeObject(True)
    rt.addModifier(obj, modifier)
    try:
        rt.snapshotAsMesh(obj)  # evaluate the node before querying Unwrap
        changes = []
        for index in range(1, modifier.numberVertices() + 1):
            p = modifier.getVertexPosition(rt.sliderTime, index)
            uv = mapping.get((p.x, p.y))
            if uv is None:
                raise ValueError("Unwrap and mesh UVs differ")
            changes.append((index, uv))
        if len(changes) != 24 or len({uv for index, uv in changes}) != 24:
            raise ValueError("unexpected active UV vertices")
        for index, (u, v) in changes:
            modifier.setVertexPosition(rt.sliderTime, index, rt.Point3(u, v, 0))
        if any(old != new for old, new in inspect_slab(rt, obj).items()):
            raise ValueError("post-check failed")
    except Exception:
        rt.deleteModifier(obj, modifier)
        raise


def main():
    import pymxs
    from pymxs import runtime as rt

    if not 1 <= CHANNEL <= 99:
        raise ValueError("invalid UV channel")
    nodes = list(rt.selection)
    with pymxs.undo(True, "pig4 slab UV"):
        for obj in nodes:
            try:
                mapping = inspect_slab(rt, obj)
                if APPLY:
                    apply_layout(rt, obj, mapping)
                print(obj.name, VISIBLE, "applied" if APPLY else "eligible (preview only)")
            except Exception as error:
                print(obj.name, "skipped:", error)


if __name__ == "__main__":
    main()
