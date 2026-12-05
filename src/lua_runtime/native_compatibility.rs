// Build-time adaptations to the pinned legacy API; no copy of upstream Aseprite.
// Legacy placeholders are not working features. Preserve created-layer fields
// actually serialized by legacy, and reject unsupported host operations before
// any local proxy mutation can look like successful document editing.
pub fn adapt(mut source: String) -> String {
    fn replace(source: &mut String, before: &str, after: &str) {
        assert_eq!(source.matches(before).count(), 1, "Legacy compatibility anchor changed: {before}");
        *source = source.replacen(before, after, 1);
    }
    for (before, after) in [
        ("app.set(\"refresh\", lua.create_function(|_, ()| Ok(()))?)?;",
         "app.set(\"refresh\", lua.create_function(|_, ()| Err::<(), _>(LuaError::RuntimeError(\"Unsupported native Lua API: app.refresh; document changes repaint after the invocation is committed.\".into())))?)?;"),
        ("command.set(\"Undo\", lua.create_function(|_, ()| Ok(()))?)?;",
         "command.set(\"Undo\", lua.create_function(|_, ()| Err::<(), _>(LuaError::RuntimeError(\"Unsupported native Lua API: app.command.Undo; use the editor Undo command after this invocation finishes.\".into())))?)?;"),
        ("command.set(\"Redo\", lua.create_function(|_, ()| Ok(()))?)?;",
         "command.set(\"Redo\", lua.create_function(|_, ()| Err::<(), _>(LuaError::RuntimeError(\"Unsupported native Lua API: app.command.Redo; use the editor Redo command after this invocation finishes.\".into())))?)?;"),
        ("methods.add_method(\"newrow\", |lua, dialog, ()| {\n            lua.create_userdata(dialog.clone())\n        });",
         "methods.add_method(\"newrow\", |_, _, ()| Err::<(), _>(LuaError::RuntimeError(\"Unsupported native Lua API: Dialog.newrow; native controls use the documented vertical form layout.\".into())));"),
        ("methods.add_method(\"repaint\", |_, _, ()| Ok(()));",
         "methods.add_method(\"repaint\", |_, _, ()| Err::<(), _>(LuaError::RuntimeError(\"Unsupported native Lua API: Dialog.repaint; Dialog.modify publishes native control changes.\".into())));"),
        ("fields.add_field_method_get(\"bounds\", |_, _| {\n            Ok(ScriptRectangle {\n                x: 0,\n                y: 0,\n                width: 0,\n                height: 0,\n            })\n        });",
         "fields.add_field_method_get(\"bounds\", |_, _| Err::<ScriptRectangle, _>(LuaError::RuntimeError(\"Unsupported native Lua API: Dialog.bounds; native window geometry is not exposed to the worker.\".into())));"),
        ("fields.add_field_method_set(\"isContinuous\", |_, layer, value: bool| {\n            layer.data.borrow_mut().continuous = value;\n            Ok(())\n        });",
         "fields.add_field_method_set(\"isContinuous\", |_, layer, value: bool| {\n            let previous = layer.data.borrow().continuous;\n            if previous == value { return Ok(()); }\n            if let Some(document) = layer.document.upgrade() {\n                let mut state = document.borrow_mut(); state.ensure_pending();\n                let before = &mut state.pending.as_mut().unwrap().before.continuous;\n                if !before.iter().any(|(data, _)| Rc::ptr_eq(data, &layer.data)) { before.push((layer.data.clone(), previous)); }\n            }\n            layer.data.borrow_mut().continuous = value;\n            layer.queue_update(\"autoLinkAnimationCels\", JsonValue::Bool(value));\n            Ok(())\n        });"),
        ("fields.add_field_method_set(\"stackIndex\", |_, layer, value: i64| {\n            layer.data.borrow_mut().stack_index = value.max(1) as u32;\n            Ok(())\n        });",
         r#"fields.add_field_method_set("stackIndex", |_, layer, value: i64| {
            let value=value.max(1) as u32;let previous=layer.data.borrow().stack_index;if previous==value {return Ok(());}
            if let Some(document)=layer.document.upgrade(){let mut state=document.borrow_mut();state.ensure_pending();let before=&mut state.pending.as_mut().unwrap().before.stacks;if !before.iter().any(|(data,_)| Rc::ptr_eq(data,&layer.data)){before.push((layer.data.clone(),previous));}}
            layer.data.borrow_mut().stack_index=value;layer.queue_update("stackIndex",JsonValue::Number(value.into()));Ok(())
        });"#),
        ("fields.add_field_method_set(\"parent\", |_, layer, value: Value| {\n            layer.data.borrow_mut().parent_group_id = match value {\n                Value::Nil => None,\n                Value::String(value) => Some(value.to_string_lossy()),\n                _ => {\n                    return Err(LuaError::RuntimeError(\n                        \"Layer.parent currently accepts another layer parent value or nil.\".into(),\n                    ));\n                }\n            };\n            Ok(())\n        });",
         r#"fields.add_field_method_set("parent", |_, layer, value: Value| {
            let parent = match value { Value::Nil => None, Value::String(value) => Some(value.to_string_lossy()), _ => return Err(LuaError::RuntimeError("Layer.parent currently accepts another layer parent value or nil.".into())) };
            let previous = layer.data.borrow().parent_group_id.clone();if previous==parent { return Ok(()); }
            if let Some(document)=layer.document.upgrade(){let mut state=document.borrow_mut();state.ensure_pending();let before=&mut state.pending.as_mut().unwrap().before.parents;if !before.iter().any(|(data,_)| Rc::ptr_eq(data,&layer.data)){before.push((layer.data.clone(),previous));}}
            layer.data.borrow_mut().parent_group_id=parent.clone();layer.queue_update("parentGroupId",parent.map(JsonValue::String).unwrap_or(JsonValue::Null));Ok(())
        });"#),
    ] { replace(&mut source, before, after); }
    replace(&mut source, "    globals.set(\"app\", app.clone())?;", r###"
    globals.set("app", app.clone())?;
    lua.load(r##"
        function app.getCompatibility()
            return {
                baseline = 'Aseprite 14fe117e853bd642672e72018166239506060cd4',
                policy = 'explicit-native-subset-v1',
                api = {
                    ['app.refresh'] = 'unsupported',
                    ['app.command.Undo'] = 'unsupported',
                    ['app.command.Redo'] = 'unsupported',
                    ['Dialog.newrow'] = 'unsupported',
                    ['Dialog.repaint'] = 'unsupported',
                    ['Dialog.bounds'] = 'unsupported',
                    ['Layer.isContinuous'] = 'host-auto-link',
                    ['Layer.stackIndex.set'] = 'host-global-stack-parent-clamp',
                    ['Layer.parent.set'] = 'host-group-id-or-nil',
                    ['Range.cels'] = 'active-layer-known-cels-only',
                    ['Layer.cels'] = 'invocation-known-cels-only',
                    ['Layer.cel'] = 'invocation-known-cels-only',
                }
            }
        end
    "##).exec()?;
"###);
    // Keep the embedded legacy test fixtures truthful in the adapted module.
    // The native created-layer placement path remains genuinely supported.
    replace(&mut source, "    known_cels: Vec<ScriptKnownCelSnapshot>,", "    known_cels: Vec<ScriptKnownCelSnapshot>,\n    continuous: Vec<(Rc<RefCell<ScriptLayerData>>, bool)>,");
    replace(&mut source, "            surface: self.snapshot(),", "            surface: self.snapshot(),\n            continuous: Vec::new(),");
    replace(&mut source, "        self.restore_surface(&checkpoint.surface);", "        self.restore_surface(&checkpoint.surface);\n        for (layer, continuous) in &checkpoint.continuous { layer.borrow_mut().continuous = *continuous; }");
    replace(&mut source, "    known_cels: Vec<ScriptKnownCelSnapshot>,", "    known_cels: Vec<ScriptKnownCelSnapshot>,\n    parents: Vec<(Rc<RefCell<ScriptLayerData>>, Option<String>)>,");
    replace(&mut source, "            surface: self.snapshot(),", "            surface: self.snapshot(),\n            parents: Vec::new(),");
    replace(&mut source, "        self.restore_surface(&checkpoint.surface);", "        self.restore_surface(&checkpoint.surface);\n        for (layer, parent) in &checkpoint.parents { layer.borrow_mut().parent_group_id = parent.clone(); }");
    replace(&mut source, "    known_cels: Vec<ScriptKnownCelSnapshot>,", "    known_cels: Vec<ScriptKnownCelSnapshot>,\n    stacks: Vec<(Rc<RefCell<ScriptLayerData>>, u32)>,");
    replace(&mut source, "            surface: self.snapshot(),", "            surface: self.snapshot(),\n            stacks: Vec::new(),");
    replace(&mut source, "        self.restore_surface(&checkpoint.surface);", "        self.restore_surface(&checkpoint.surface);\n        for (layer, stack) in &checkpoint.stacks { layer.borrow_mut().stack_index = *stack; }");
    // Active and foreign layer snapshots use real host flags; new native layers default off.
    assert_eq!(source.matches("            continuous: true,\n            parent_group_id: context.layer_group_id.clone(),").count(), 2);
    source = source.replace("            continuous: true,\n            parent_group_id: context.layer_group_id.clone(),", "            continuous: context.layer_auto_link,\n            parent_group_id: context.layer_group_id.clone(),");
    replace(&mut source, "                    continuous: true,", "                    continuous: layer.get(\"autoLinkAnimationCels\").and_then(JsonValue::as_bool).unwrap_or(false),");
    assert_eq!(source.matches("                continuous: true,").count(), 2);
    source = source.replace("                continuous: true,", "                continuous: false,");
    replace(&mut source, "            locked: metadata.locked,\n            frame_number:", "            locked: metadata.locked,\n            auto_link_animation_cels: metadata.continuous,\n            frame_number:");
    replace(&mut source, "            layer_locked: false,", "            layer_locked: false,\n            layer_auto_link: false,");
    replace(&mut source, "                                app.refresh()\n", "                                assert(not pcall(function() app.refresh() end))\n");
    replace(&mut source, "                            app.command.Undo()\n", "                            assert(not pcall(function() app.command.Undo() end))\n");
    replace(&mut source, "                            app.command.Redo()\n", "                            assert(not pcall(function() app.command.Redo() end))\n");
    source
}
