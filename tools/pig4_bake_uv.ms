-- Load this file, then call pig4BakeUV() on selected meshes before baking.
-- Default: report only. To leave new modifiers: pig4BakeUV channel:2 size:512 apply:true
-- The bake and OBJ export must use this channel. Existing CompleteMaps must be rebaked.
fn pig4UVArea node channel =
(
    local m = snapshotAsMesh node
    if not (meshop.getMapSupport m channel) do return undefined
    if (meshop.getNumMapFaces m channel) != m.numfaces do return undefined
    local area = 0.0
    for i = 1 to m.numfaces do
    (
        local ids = meshop.getMapFace m channel i
        local v1 = meshop.getMapVert m channel (ids.x as integer)
        local v2 = meshop.getMapVert m channel (ids.y as integer)
        local v3 = meshop.getMapVert m channel (ids.z as integer)
        area += abs ((cross (v2-v1) (v3-v1)).z)
    )
    area * 0.5
)

fn pig4BakeUV channel:2 size:512 gap:6 angle:45.0 apply:false =
(
    if channel < 1 or channel > 99 or size < 32 or gap < 1 or gap*2 >= size or angle <= 0 or angle > 90 do
        throw "Invalid UV channel, size, spacing or angle"
    local nodes = selection as array
    local added = 0
    local spacing = (gap as float) / size
    undo "pig4 bake UV" on
    (
        for obj in nodes where (superclassof obj == GeometryClass and not (matchPattern obj.name pattern:"PH_*" ignoreCase:true)) do
        (
            local modUV = undefined
            try
            (
                local before = pig4UVArea obj channel
                format "pig4: % channel % area sum %\n" obj.name channel before
                if apply do
                (
                    local instances = #()
                    InstanceMgr.GetInstances obj &instances
                    if instances.count > 1 or isGroupMember obj or obj.isFrozen then
                        format "pig4: skipping instance, group member or frozen object %\n" obj.name
                    else
                    (
                        select obj
                        modUV = Unwrap_UVW()
                        modUV.name = "pig4 bake UV " + (channel as string)
                        modUV.setAlwaysEdit false
                        modUV.setMapChannel channel
                        modUV.setApplyToWholeObject true
                        addModifier obj modUV
                        -- Normalize, layout type 2, allow rotation and filling holes.
                        modUV.flattenMap angle #([1,0,0],[-1,0,0],[0,1,0],[0,-1,0],[0,0,1],[0,0,-1]) spacing true 2 true true
                        local after = pig4UVArea obj channel
                        if after == undefined or after <= 0 or after > 1.0001 do throw "Invalid unwrap"
                        format "pig4: % new area sum %\n" obj.name after
                        added += 1
                    )
                )
            )
            catch
            (
                format "pig4: % failed: %\n" obj.name (getCurrentException())
                if modUV != undefined and (findItem (obj.modifiers as array) modUV) > 0 do deleteModifier obj modUV
            )
        )
        if apply and nodes.count > 0 do select nodes
    )
    added
)
