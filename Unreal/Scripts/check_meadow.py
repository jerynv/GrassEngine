"""Test saved assets and optionally round-trip a new level in a disposable project."""
from pathlib import Path
from math import isclose
import csv
import time
import unreal as u

assert u.SystemLibrary.is_unattended()
assert u.Paths.get_base_filename(u.Paths.get_project_file_path()) == 'Meadow'
world = u.EditorLoadingAndSavingUtils.load_map('/Game/Meadow')
actors = u.get_editor_subsystem(u.EditorActorSubsystem)
fields = [actor for actor in actors.get_all_level_actors() if isinstance(actor, u.GrassField)]
assert len(fields) == 1
field = fields[0]
assert field.get_patch_count() == 54000
cover = u.load_asset('/GrassEngine/Meadow/MF_GrassCover')
assert isinstance(cover, u.MaterialFunction) and cover.get_editor_property('expose_to_library')
expressions = u.MaterialEditingLibrary.get_material_function_expressions(cover)
inputs = {str(n.get_editor_property('input_name')):n for n in expressions
          if isinstance(n,u.MaterialExpressionFunctionInput)}
assert set(inputs)=={'Soil','Planting','CullCm','FarColor','Rim'}, inputs
assert all(n.get_editor_property('use_preview_value_as_default')==(name!='Soil') for name,n in inputs.items())
for name,expected in [('CullCm',7200.),('Planting',1.),('Rim',0.)]:
    assert inputs[name].get_editor_property('preview_value').get_editor_property('x')==expected
assert any(isinstance(n,u.MaterialExpressionTextureObject) and
           n.get_editor_property('texture')==u.load_asset('/GrassEngine/Valley/T_GrassBed') for n in expressions)
u.log('MEADOW_CHECK reusable grass cover, texture and field defaults passed')
assert field.get_editor_property('baked_mask_size').x==0
assert field.grass.get_instance_count() > 40000
assert field.seed_heads.get_instance_count() > 6000
assert not field.is_actor_tick_enabled()
for component, counts in [(field.grass,[648,240,84,20]), (field.seed_heads,[728,256,84,20])]:
    mesh = component.get_editor_property('static_mesh')
    assert mesh and mesh.get_num_lods() == 4
    assert u.GrassAssetBuilder.has_grass_transitions(component), component.get_name()
    assert [u.GrassAssetBuilder.triangles(mesh, i) for i in range(4)] == counts
    assert component.get_material(0).get_name() == 'M_Blade'
    assert component.get_collision_enabled() == u.CollisionEnabled.NO_COLLISION
    for i in [0,15,64,238]:
        p = component.get_instance_transform(i).translation
        assert isclose(p.z, u.GrassAssetBuilder.height_at(p.x,p.y), abs_tol=.05)
u.log('MEADOW_CHECK saved field, materials, mesh levels, collision and hills passed')

# An actor created in a fresh world gets the content distributed with the plugin.
world = u.EditorLoadingAndSavingUtils.new_blank_map(False)
cloud = u.load_asset('/GrassEngine/Valley/M_CloudLab')
assert isinstance(cloud,u.Material) and cloud.get_editor_property('material_domain')==u.MaterialDomain.MD_VOLUME
assert cloud.get_editor_property('used_with_volumetric_cloud')
assert isinstance(u.load_asset('/GrassEngine/Valley/T_CloudCells'), u.VolumeTexture)
sky = actors.spawn_actor_from_class(u.GrassCloudSky, u.Vector(0,0,0))
assert isinstance(sky.get_editor_property('clouds'),u.VolumetricCloudComponent)
sky.set_weather(-2147483648, u.GrassCloud.SUPERCELL)
sky.set_wind_rate(0)
sky.set_weather_time(45)
assert sky.seed==-2147483648 and sky.family==u.GrassCloud.SUPERCELL
assert sky.get_editor_property('wind_rate')==0
assert actors.destroy_actor(sky)
u.log('MEADOW_CHECK cloud material, cells and sky actor passed')
field = actors.spawn_actor_from_class(u.GrassField, u.Vector(0,0,0))
assert field.get_patch_count() == 12000
assert field.get_editor_property('clump_mesh').get_name() == 'SM_Sward'
assert field.get_editor_property('material').get_name() == 'M_Blade'


def rebuild(n, seed=1337, flowering=.16):
    field.set_editor_property('clump_count', n)
    field.set_editor_property('seed', seed)
    field.set_editor_property('flowering_fraction', flowering)
    start = time.perf_counter()
    field.rebuild()
    return round((time.perf_counter()-start)*1000,3)


def snapshot():
    values = []
    for component in (field.grass,field.seed_heads):
        for idx in range(component.get_instance_count()):
            trans = component.get_instance_transform(idx)
            p,q,s = trans.translation,trans.rotation,trans.scale3d
            values.append((p.x,p.y,p.z,q.x,q.y,q.z,q.w,s.x,s.y,s.z))
    return values


rebuild(1237)
first = snapshot()
rebuild(1237)
assert first == snapshot() and len(first) == 1237
rebuild(1237,seed=867)
assert first != snapshot()
rebuild(321,flowering=0)
assert field.grass.get_instance_count() == 321 and field.seed_heads.get_instance_count() == 0
rebuild(331,flowering=1)
assert field.grass.get_instance_count() == 0 and field.seed_heads.get_instance_count() == 331
rebuild(225)
assert field.get_patch_count() == 225
u.log('MEADOW_CHECK stable transforms, seed changes and both end points of flowering fraction passed')

for asset,count in [('Black',0),('WhiteSquareTexture',225),(None,225)]:
    source = u.load_asset('/Engine/EngineResources/'+asset) if asset else None
    if asset:
        assert isinstance(source,u.Texture2D)
    field.set_editor_property('density_texture',source)
    rebuild(225)
    assert field.get_patch_count() == count, (asset,field.get_patch_count())
    assert bool(field.get_editor_property('baked_mask_size').x) == bool(asset)
mesh = field.get_editor_property('clump_mesh')
field.set_editor_property('clump_mesh',None)
field.rebuild()
assert field.get_patch_count()==0
field.set_editor_property('clump_mesh',mesh)
rebuild(225)
assert field.get_patch_count()==225
u.log('MEADOW_CHECK empty, white and removed density masks plus mesh removal passed')

field.set_editor_property('surface', u.GrassSurface.TRACE_WORLD_STATIC)
field.set_editor_property('extent',u.Vector2D(240,240))
rebuild(100)
assert field.get_patch_count() == 0
cube = actors.spawn_actor_from_class(u.StaticMeshActor,u.Vector(0,0,-20))
assert cube.static_mesh_component.set_static_mesh(u.load_asset('/Engine/BasicShapes/Cube.Cube'))
cube.static_mesh_component.set_collision_profile_name('BlockAll')
cube.static_mesh_component.set_collision_object_type(u.CollisionChannel.ECC_WORLD_STATIC)
cube.static_mesh_component.set_collision_enabled(u.CollisionEnabled.QUERY_AND_PHYSICS)
cube.set_actor_scale3d(u.Vector(12,12,1))
probe = u.SystemLibrary.line_trace_single_for_objects(world, u.Vector(0,0,400), u.Vector(0,0,-400),
    [u.ObjectTypeQuery.ECC_WORLD_STATIC], False, [], u.DrawDebugTrace.NONE, True)
assert probe, 'Use the full editor for the physics scene. See check_meadow.py launch instructions.'
rebuild(100)
assert field.get_patch_count() == 100, field.get_patch_count()
assert all(abs(row[2]-30)<.1 for row in snapshot())
cube.set_actor_rotation(u.Rotator(pitch=36, yaw=0, roll=0),False)
field.set_editor_property('max_slope_degrees', 25)
rebuild(100)
assert field.get_patch_count() == 0
field.set_editor_property('max_slope_degrees', 45)
rebuild(100)
assert field.get_patch_count() == 100
assert max(row[2] for row in snapshot()) - min(row[2] for row in snapshot()) > 200
u.log('MEADOW_CHECK terrain holes, hit height and slope rejection passed')
field.set_editor_property('surface', u.GrassSurface.PLANE)
field.set_wind(u.Vector2D(0,1),1.5,1)
field.set_bend_at(u.Vector(3,4,5),41)
assert isinstance(field.grass.get_material(0), u.MaterialInstanceDynamic)
field.track_actor(cube)
assert field.is_actor_tick_enabled()
field.track_actor(None)
assert not field.is_actor_tick_enabled()
u.log('MEADOW_CHECK wind, contact and tick activation passed')
for count in [12000,54000]:
    times = [rebuild(count) for _ in range(5)]
    assert field.get_patch_count() == count
    u.log(f'MEADOW_SUBMIT count={count} ms={times}')
# Verify the public River Valley actor in the saved sample and with default
# constructor assets. The source map intentionally stores only a seed and references.
world = u.EditorLoadingAndSavingUtils.load_map('/Game/RiverValley')
basins = [a for a in actors.get_all_level_actors() if isinstance(a,u.RiverValley)]
assert len(basins)==1
basin = basins[0]
assert len(basin.groves)==57 and len(basin.terrain_tiles)==36 and len(basin.mountain_tiles)==8
assert world.get_world_settings().get_editor_property('default_game_mode')==u.RiverValleyGameMode.static_class()
basin.generate(1337)
assert u.load_asset('/GrassEngine/Valley/T_GrassBed')
for index in range(47,57):
    component = basin.groves[index]
    radius = 7750 if index==54 else 4650
    assert component.get_editor_property('instance_start_cull_distance') == round(radius*.68)
    assert component.get_editor_property('instance_end_cull_distance') == radius
    assert not component.get_editor_property('world_position_offset_disable_distance')
u.log('VALLEY_CHECK ground cover, reed and herb fade ranges passed')


def record(b):
    sizes = tuple(g.get_instance_count() for g in b.groves)
    stats = (b.trees,b.shrubs,b.rocks,b.herbs,b.deadwood,b.get_patch_count())
    assert sum(sizes)==sum(stats[:4])
    assert b.plant_count()==b.trees+b.shrubs+b.herbs
    assert all(0<v for v in stats)
    assert b.get_patch_count()<b.get_editor_property('clump_count')
    for group in (b.grass,b.seed_heads):
        assert u.GrassAssetBuilder.has_grass_transitions(group), group.get_name()
    sample = b.sample_surface(u.Vector2D(0,0))
    assert sample and len(sample)==4 and sample[1]>sample[0], sample
    flow,depth = b.sample_current(u.Vector2D(0,0))
    assert flow.y<0 and abs(depth-sample[1]+sample[0])<.01,(flow,depth,sample)
    assert b.sample_current(u.Vector2D(1e6,0)) is None
    assert b.sample_surface(u.Vector2D(1.7e6,0)) is None
    distant = b.sample_surface(u.Vector2D(1e6,0))
    assert bool(distant)==bool(b.mountain_triangles)
    if distant:
        assert distant[0]==distant[1] and b.travel_extent_metres()==16384
    assert b.read_plant(-1) is None and b.read_plant(b.plant_count()) is None
    plants = [b.read_plant(k) for k in [0,b.trees,b.trees+b.shrubs,b.plant_count()-1]]
    assert all(p.family and p.population>0 and 0<=p.vitality<=1 for p in plants)
    assert plants[-1].stage=='Herb'
    assert not b.is_actor_tick_enabled()
    return sizes,stats,tuple(sample),[(p.family,p.stage,p.root_local_cm.to_tuple()) for p in plants]


def ranges(b):
    assert len(b.mountain_tiles)==8
    collision = (u.CollisionEnabled.QUERY_AND_PHYSICS if b.get_editor_property('terrain_collision')
                 else u.CollisionEnabled.NO_COLLISION)
    assert all(m.get_owner()==b and m.get_num_sections()==2 and
               m.get_collision_enabled()==collision for m in b.mountain_tiles)
    assert b.timber_triangles>0
    return b.mountain_triangles,b.timber_triangles,b.highest_summit_metres


baseline = record(basin)
compact = ranges(basin)
assert 0<compact[0]<300000 and 3700<compact[2]<4000, compact
assert basin.get_editor_property('mountain_detail')==u.MountainDetail.VALLEY
basin.set_editor_property('mountain_detail',u.MountainDetail.FULL)
basin.rebuild_mountains()
full = ranges(basin)
assert full[0]>1048576 and full[1]==compact[1] and full[2]>=compact[2] and record(basin)==baseline
basin.set_editor_property('mountain_detail',u.MountainDetail.OFF)
basin.rebuild_mountains()
assert not basin.mountain_triangles and not basin.highest_summit_metres and not basin.timber_triangles
assert all(m.get_num_sections()==0 for m in basin.mountain_tiles)
assert record(basin)==baseline
basin.set_editor_property('mountain_detail',u.MountainDetail.VALLEY)
assert not basin.get_editor_property('cache_mountain_shape')
basin.set_editor_property('cache_mountain_shape',True)
basin.set_editor_property('mountain_height_scale',.5)
basin.rebuild_mountains()
half = ranges(basin)
assert .48<half[2]/compact[2]<.52 and half[1]==compact[1] and record(basin)==baseline
basin.set_editor_property('mountain_height_scale',1.)
basin.rebuild_mountains()
assert ranges(basin)==compact
u.log(f'VALLEY_CHECK mountains {compact} versus full {full}, scale, collision and ecology passed')
assert basin.region_name()=='Floodplain' and basin.reach_name()=='River island'
other = basin.next_habitat_seed()
assert other!=1337 and basin.get_editor_property('seed')==1337
basin.generate(other)
assert basin.region_name()=='River gorge' and basin.reach_name()=='Rapids'
basin.generate(1337)
assert ranges(basin)==compact

# Apply each edit in both orders. Prime at natural height before starting the
# clock so the second result cannot benefit from the first one's cache.
trials = []
levels = [.35,.5,.75,.95,1.05,1.25,1.45,1.55]
for pair, height in enumerate(levels + levels[::-1]):
    results = {}
    timing = {}
    for cached in (bool(pair%2), not bool(pair%2)):
        basin.set_editor_property('cache_mountain_shape',cached)
        basin.set_editor_property('mountain_height_scale',1.)
        basin.rebuild_mountains()
        assert ranges(basin)==compact
        basin.set_editor_property('mountain_height_scale',height)
        start = time.perf_counter()
        basin.rebuild_mountains()
        timing[cached] = round(1000*(time.perf_counter()-start),4)
        results[cached] = ranges(basin)
    assert results[True]==results[False] and record(basin)==baseline
    trials.append([pair,int(pair%2),height,*results[True],timing[False],timing[True]])
timings = Path(u.Paths.convert_relative_path_to_full(u.Paths.project_saved_dir()))/'GrassCapture/relief.csv'
timings.parent.mkdir(parents=True,exist_ok=True)
with timings.open('w',newline='') as f:
    writer = csv.writer(f,lineterminator='\n')
    writer.writerow('pair cached_first scale rock timber peak_m fresh_ms cached_ms'.split())
    writer.writerows(trials)
basin.set_editor_property('mountain_height_scale',1.)
basin.set_editor_property('cache_mountain_shape',False)
basin.rebuild_mountains()
assert ranges(basin)==compact and record(basin)==baseline
for k in range(57):
    mesh = basin.groves[k].get_editor_property('static_mesh')
    assert mesh and mesh.get_num_lods()==3, k
    counts = [u.GrassAssetBuilder.triangles(mesh,j) for j in range(3)]
    assert counts[0]>counts[1]>counts[2]>0,(k,counts)
    assert basin.groves[k].get_num_materials()==(2 if k<36 else 1)
    assert basin.groves[k].get_collision_enabled()==u.CollisionEnabled.NO_COLLISION
assert basin.get_editor_property('soil').get_name()=='M_Floodplain'
assert basin.get_editor_property('water').get_name()=='M_River'
for season in [u.ValleySeason.WINTER,u.ValleySeason.SPRING,u.ValleySeason.AUTUMN,u.ValleySeason.SUMMER]:
    basin.set_season(season)
    assert ranges(basin)==compact
    assert record(basin)==baseline
    assert basin.groves[47].is_visible()==(season!=u.ValleySeason.WINTER)
    assert basin.groves[54].is_visible()
basin.generate(17)
assert record(basin)!=baseline and basin.region_name()=='Hardwood forest'
basin.generate(1337)
assert record(basin)==baseline
u.log(f'VALLEY_CHECK 57 instancers, 36 tiles, seed replay, plant census, four seasons {baseline[1]}')

world = u.EditorLoadingAndSavingUtils.new_blank_map(False)
basin = actors.spawn_actor_from_class(u.RiverValley,u.Vector(0,0,0))
assert basin.get_editor_property('terrain_collision')
basin.generate(1337)
assert record(basin)==baseline
# Hit all four stitched strips, a high ridge and a kilometre of river.
for x,y in [(-1243,872),(1621,143),(-392,-425),(8223,-2015),
            (10415,22416),(-5734,-22416),(22416,-12607),(-22416,8512),
            (98612,138946),(3950,151463),(-181136,-14133),
            (353193,221490),(-783116,101028),(101518,-842001),(135723,781500),(-1300112,-1133704)]:
    probe = u.SystemLibrary.line_trace_single_for_objects(world,u.Vector(x,y,650000),u.Vector(x,y,-120000),
        [u.ObjectTypeQuery.ECC_WORLD_STATIC],True,[],u.DrawDebugTrace.NONE,True)
    assert probe,(x,y)
    xy = u.Vector2D(x,y)
    z = basin.sample_walking_surface(xy,False)
    assert z >= basin.sample_surface(xy)[0]
    hit = probe.to_tuple()[4]
    assert abs(hit.z-z)<.1,(x,y,hit,z)
u.log('VALLEY_CHECK new actor, asset defaults, collision traces and triangle agreement')
assert len(basin.woodland)==3 and all(g.get_instance_count()>0 for g in basin.woodland)
assert all(g.get_collision_enabled()==u.CollisionEnabled.NO_COLLISION for g in basin.woodland)
basin.update_ground_cover(u.Vector2D(93100,70551))
assert basin.get_patch_count()>=baseline[1][-1]
basin.set_editor_property('mountain_detail',u.MountainDetail.TRAVERSE)
def ridge_contacts(scale):
    basin.set_editor_property('mountain_height_scale',scale)
    basin.rebuild_mountains()
    peak = basin.summit_metres
    assert abs(peak.z-basin.highest_summit_metres)<.001
    basin.update_ground_cover(u.Vector2D(100*peak.x,100*peak.y))
    attached = []
    for group in basin.summit_outcrops:
        n = group.get_instance_count()
        assert n>0
        for i in range(0,n,max(1,n//12)):
            root = group.get_instance_transform(i).translation
            xy = u.Vector2D(root.x,root.y)
            land = basin.sample_surface(xy)[0]
            assert -.25 < land-root.z < 480,(root,land)
            attached.append((root.x,root.y,root.z))
    return (peak.z,attached)
full_height = ridge_contacts(1.)
lower = ridge_contacts(.73)
assert lower[0]<full_height[0] and lower[1]!=full_height[1]
assert ridge_contacts(1.)==full_height
u.log('VALLEY_CHECK summit rocks followed two changes of relief and returned to their original positions')
basin.set_editor_property('highlands',True)
basin.set_editor_property('mountain_detail',u.MountainDetail.TRAVERSE)
basin.generate(1337)
assert basin.region_name()=='Highlands' and basin.reach_name()=='Glacial lake'
assert basin.mountain_triangles>0 and not basin.timber_triangles
assert len(basin.outcrops)==12 and all(g.get_instance_count()>0 for g in basin.outcrops)
assert all(g.get_instance_count()==0 for g in basin.woodland)
assert basin.trees>0 and basin.herbs>0 and basin.shrubs>0
assert not basin.grass.get_instance_count() and not basin.seed_heads.get_instance_count()
assert basin.sample_surface(u.Vector2D(-39000.,0.))[0]<-1000.
assert basin.sample_surface(u.Vector2D(-39000.,0.))[1]==0
peak = basin.summit_metres
assert abs(peak.z-basin.highest_summit_metres)<.001
trace_points = ((751.,-11024.),(30876.,27062.),(41048.,37465.),(59532.,31248.),
                (53958.,56941.),(79490.,82000.),(-156710.,30560.),(381975.,-466231.),
                (peak.x*100+414.,peak.y*100-333.),(peak.x*100-1258.,peak.y*100+774.))
stops = {}
for x,y in (*trace_points,*reversed(trace_points)):
    here = u.Vector2D(x,y)
    basin.update_ground_cover(here)
    probe = u.SystemLibrary.line_trace_single_for_objects(world,u.Vector(x,y,650000),u.Vector(x,y,-120000),
        [u.ObjectTypeQuery.ECC_WORLD_STATIC],True,[],u.DrawDebugTrace.NONE,True)
    z = basin.sample_walking_surface(here,False)
    assert z >= basin.sample_surface(here)[0]
    assert probe and abs(probe.to_tuple()[4].z-z)<.1, (x,y,z,probe)
    current = z,basin.get_patch_count()
    if (x,y) in stops:
        assert current==stops[x,y]
    stops[x,y] = current
assert all(stops[point][1]>0 for point in trace_points[:6])
# Both vegetation scales respond to the same actor, and toggling the
# middle distance must leave the near blades and the surface untouched.
here = u.Vector2D(*trace_points[1])
with_tufts = stops[trace_points[1]][1]
basin.set_editor_property('distant_tufts',False)
basin.update_ground_cover(here)
assert 0 < basin.get_patch_count() < with_tufts
basin.set_editor_property('distant_tufts',True)
basin.update_ground_cover(here)
assert basin.get_patch_count()==with_tufts
assert u.GrassAssetBuilder.triangles(u.load_asset('/GrassEngine/Valley/SM_Tussock'),0)==20
# Look at actual near grass on the cliff, including the places where
# a shelf carries a root several metres above the bare terrain.
basin.update_ground_cover(u.Vector2D(53600,13500))
shelves = 0
for tile in basin.get_components_by_class(basin.grass.get_class()):
    for i in range(0,tile.get_instance_count(),5):
        tuft = tile.get_instance_transform(i)
        p = tuft.translation
        xy = u.Vector2D(p.x,p.y)
        if p.z < basin.sample_surface(xy)[0]+30:
            continue
        z = basin.sample_walking_surface(xy,False)
        assert abs(z-p.z-2.9)<.2,(xy,z,p.z)
        q = tuft.rotation
        assert 1-2*(q.x*q.x+q.y*q.y)>.729
        shelves += 1
assert shelves>20,shelves
u.log(f'VALLEY_CHECK {shelves} grass roots on upward facing rock shelves')
# Sample several seeded copies of each solid, including pitched sections of
# wall and overlapping crags. Check both the height query and a physics ray.
assert basin.sample_walking_surface(u.Vector2D(-39000,0))==0
assert basin.sample_walking_surface(u.Vector2D(-39000,0),False)<-1000
assert basin.sample_walking_surface(u.Vector2D(1.7e6,0)) is None
walkable = []
assert len(basin.summit_outcrops)==5
for k,group in enumerate([*basin.outcrops,*basin.summit_outcrops]):
    assert group.get_instance_count()>0
    assert group.get_collision_enabled()==u.CollisionEnabled.QUERY_AND_PHYSICS
    mesh = group.get_editor_property('static_mesh')
    counts = [u.GrassAssetBuilder.triangles(mesh,i) for i in range(3)]
    assert counts[0]>counts[1]>=counts[2]>0
    raised = 0
    for j in range(10):
        p = group.get_instance_transform(group.get_instance_count()*(2*j+1)//20).translation
        xy = u.Vector2D(p.x,p.y)
        baseline_z = basin.sample_surface(xy)[0]
        z = basin.sample_walking_surface(xy,False)
        probe = u.SystemLibrary.line_trace_single_for_objects(world,u.Vector(p.x,p.y,baseline_z+5000),
            u.Vector(p.x,p.y,baseline_z-100),[u.ObjectTypeQuery.ECC_WORLD_STATIC],False,
            [],u.DrawDebugTrace.NONE,True)
        assert probe and abs(probe.to_tuple()[4].z-z)<.1, (k,j,xy,z,baseline_z,probe)
        if z>baseline_z+2:
            walkable.append((xy,z))
            raised += 1
    assert raised>0,(k,raised)
basin.set_editor_property('terrain_collision',False)
basin.generate(1337)
assert all(g.get_collision_enabled()==u.CollisionEnabled.NO_COLLISION for g in [*basin.outcrops,*basin.summit_outcrops])
for xy,z in walkable:
    assert abs(basin.sample_walking_surface(xy,False)-z)<.1,(xy,z)
u.log(f'VALLEY_CHECK 170 stone traces, {len(walkable)} raised contacts replayed without physics')
basin.set_editor_property('terrain_collision',True)
basin.set_grass_shadows(False)
basin.set_grass_shadows(True)
basin.set_editor_property('highlands',False)
basin.set_editor_property('mountain_detail',u.MountainDetail.VALLEY)
basin.generate(1337)
assert record(basin)==baseline
assert all(not g.get_instance_count() for g in basin.summit_outcrops)
u.log('VALLEY_CHECK Highland collision, shore, pasture, ridge, outer range and return passed')
if '-ValleyRoundTrip' in u.SystemLibrary.get_command_line():
    # Only the disposable extraction created by check_release.py gets this marker.
    root = Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))
    assert (root/'.disposable-fixture').is_file()
    dest = root/'Content/Probe.umap'
    assert not dest.exists()
    basin.generate(-72635)
    basin.set_season(u.ValleySeason.AUTUMN)
    sky = actors.spawn_actor_from_class(u.GrassCloudSky, u.Vector(0,0,0))
    sky.set_weather(-977,u.GrassCloud.LENTICULAR)
    sky.set_wind_rate(.25)
    sky.set_editor_property('density',.4)
    stored = record(basin)
    stored_range = ranges(basin)
    assert u.EditorLoadingAndSavingUtils.save_map(world,'/Game/Probe')
    u.log(f'VALLEY_CHECK saved test level bytes={dest.stat().st_size}')
    u.EditorLoadingAndSavingUtils.new_blank_map(False)
    world = u.EditorLoadingAndSavingUtils.load_map('/Game/Probe')
    sky, = [a for a in actors.get_all_level_actors() if isinstance(a,u.GrassCloudSky)]
    assert sky.seed==-977 and sky.family==u.GrassCloud.LENTICULAR
    assert sky.get_editor_property('wind_rate')==.25 and isclose(sky.density,.4,abs_tol=1e-5)
    basin, = [a for a in actors.get_all_level_actors() if isinstance(a,u.RiverValley)]
    assert dest.stat().st_size<1024*1024, 'Level should contain only inputs and component metadata'
    assert basin.grass and basin.seed_heads and basin.channels and all(basin.terrain_tiles) and all(basin.groves)
    assert all(g.get_owner()==basin for g in [basin.grass,basin.seed_heads,basin.channels,*basin.terrain_tiles,*basin.groves])
    assert basin.get_editor_property('seed')==-72635
    assert basin.get_editor_property('season')==u.ValleySeason.AUTUMN
    basin.rebuild()
    assert record(basin)==stored and ranges(basin)==stored_range
    u.log('VALLEY_SAVE_PASS')
    import runpy
    runpy.run_path(str(Path(__file__).resolve().parents[2]/'tests/saved_field.py'))
u.log('VALLEY_CHECK_PASS')
u.log('MEADOW_CHECK_PASS')
