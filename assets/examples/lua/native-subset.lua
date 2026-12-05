-- Native compatibility example: the worker commits returned edits atomically.
-- No app.refresh() is needed after committing a document edit.
local compatibility = app.getCompatibility()
assert(compatibility.policy == 'explicit-native-subset-v1')
local sprite = app.activeSprite
local original = app.activeLayer
local layer = sprite:newLayer()
layer.name = original.name .. ' Copy'
-- Placement is supported for layers created in this invocation. Existing
-- layers must be moved/grouped through the editor's actual layer commands.
layer.parent = original.parent
layer.stackIndex = original.stackIndex
local image = app.activeCel.image:clone()
sprite:newCel(layer, app.activeFrame, image, app.activeCel.position)
app.activeLayer = layer
