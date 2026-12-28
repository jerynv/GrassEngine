"""UE 5.8 regression fixture for saved Grass Field subobjects and instance data.

The old actor was saved by the 0.3.0 Mac release. The inclined collision
mesh was removed before saving, so a second trace cannot reproduce it.
Run from check_release.py in a temporary copy of Meadow. To regenerate
the two fixtures, run this as an editor script on an extracted 0.3.0
sample marked .disposable-fixture with -GrassUpgradeBaseline.
"""
import hashlib
import json
from pathlib import Path
import struct
import unreal as u

root = Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))
assert u.SystemLibrary.is_unattended() and (root/'.disposable-fixture').is_file()
actors = u.get_editor_subsystem(u.EditorActorSubsystem)
destination = root/'Content/LegacyField.umap'
reference = root/'LegacyField.json'


def signature(field, upgraded):
    result = []
    groups = field.get_components_by_class(u.HierarchicalInstancedStaticMeshComponent)
    assert len(groups) == 2
    for batch in (field.grass, field.seed_heads):
        assert batch in groups and batch.get_attach_parent()==field.root_component
        if upgraded:
            assert batch.get_class().get_name()=='GrassBatchComponent'
            assert u.GrassAssetBuilder.has_grass_transitions(batch)
        else:
            assert batch.get_class().get_name()=='HierarchicalInstancedStaticMeshComponent'
        count = batch.get_instance_count()
        data = list(batch.get_editor_property('per_instance_sm_custom_data'))
        assert len(data)==2*count and count>0
        spatial = hashlib.sha256()
        heights = []
        for i in range(count):
            t = batch.get_instance_transform(i, world_space=True)
            p, q, s = t.translation, t.rotation, t.scale3d
            heights.append(p.z)
            spatial.update(struct.pack('<10d', p.x,p.y,p.z,q.x,q.y,q.z,q.w,s.x,s.y,s.z))
        assert max(heights)-min(heights)>100
        result.append(dict(instances=count, transforms=spatial.hexdigest(),
                           instance_data=hashlib.sha256(struct.pack(f'<{len(data)}f', *data)).hexdigest(),
                           mesh=batch.get_editor_property('static_mesh').get_name(),
                           material=batch.get_material(0).get_name(),
                           shadow=batch.get_editor_property('cast_shadow'),
                           cull=batch.get_editor_property('instance_end_cull_distance')))
    assert field.get_patch_count()==113
    return result


def load(name):
    u.EditorLoadingAndSavingUtils.new_blank_map(False)
    world = u.EditorLoadingAndSavingUtils.load_map('/Game/'+name)
    items = actors.get_all_level_actors()
    assert not any(isinstance(a,u.StaticMeshActor) for a in items)
    field, = [a for a in items if isinstance(a,u.GrassField)]
    return world, field


if '-GrassUpgradeBaseline' in u.SystemLibrary.get_command_line():
    assert json.loads((root/'Plugins/GrassEngine/GrassEngine.uplugin').read_text())['VersionName']=='0.3.0'
    assert not destination.exists() and not reference.exists()
    world = u.EditorLoadingAndSavingUtils.new_blank_map(False)
    slab = actors.spawn_actor_from_class(u.StaticMeshActor,u.Vector(0,0,-20))
    mesh = slab.static_mesh_component
    assert mesh.set_static_mesh(u.load_asset('/Engine/BasicShapes/Cube.Cube'))
    mesh.set_collision_profile_name('BlockAll')
    mesh.set_collision_object_type(u.CollisionChannel.ECC_WORLD_STATIC)
    mesh.set_collision_enabled(u.CollisionEnabled.QUERY_AND_PHYSICS)
    slab.set_actor_scale3d(u.Vector(14,14,1))
    slab.set_actor_rotation(u.Rotator(pitch=32,yaw=0,roll=0),False)
    field = actors.spawn_actor_from_class(u.GrassField,u.Vector(27,-43,34))
    for k, v in dict(surface=u.GrassSurface.TRACE_WORLD_STATIC, extent=u.Vector2D(226,292),
                     clump_count=113, seed=-821, flowering_fraction=.37, cull_distance=5860,
                     detail_distance_scale=.77, cast_grass_shadows=True).items():
        field.set_editor_property(k,v)
    field.rebuild()
    assert actors.destroy_actor(slab)
    saved = signature(field,False)
    assert u.EditorLoadingAndSavingUtils.save_map(world,'/Game/LegacyField')
    world,field = load('LegacyField')
    assert signature(field,False)==saved
    reference.write_text(json.dumps(saved,indent=2)+'\n')
    u.log('GRASS_UPGRADE_BASELINE')
else:
    assert '-ValleyRoundTrip' in u.SystemLibrary.get_command_line()
    expected = json.loads(reference.read_text())
    assert not (root/'Content/UpgradedField.umap').exists()
    world,field = load('LegacyField')
    assert signature(field,True)==expected
    assert u.EditorLoadingAndSavingUtils.save_map(world,'/Game/UpgradedField')
    _,field = load('UpgradedField')
    assert signature(field,True)==expected
    u.log('GRASS_UPGRADE_PASS saved transforms, instance data and settings match')
