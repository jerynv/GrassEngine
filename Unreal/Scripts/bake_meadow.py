"""Build the distributed meshes, materials and example level in the Meadow project."""
from pathlib import Path
import json
import os
import time
import unreal as u

assert u.Paths.get_base_filename(u.Paths.get_project_file_path()) == 'Meadow'
assert u.SystemLibrary.is_unattended() and '-GrassAssetBake' in u.SystemLibrary.get_command_line()
sources = Path(__file__).resolve().parents[1] / 'Materials'
tools = u.AssetToolsHelpers.get_asset_tools()
assets = u.EditorAssetLibrary
lib = u.MaterialEditingLibrary
baker = u.GrassAssetBuilder
prop = u.MaterialProperty


def save(asset):
    assert asset and assets.save_loaded_asset(asset, only_if_is_dirty=False), asset
    return asset


class Graph:
    def __init__(self, folder, name, function=False):
        path = folder + '/' + name
        assert not assets.does_asset_exist(path), 'Bake into a fresh staging project with meadow.py'
        if function:
            self.mat = tools.create_asset(name, folder, u.MaterialFunction, u.MaterialFunctionFactoryNew())
            self.create = lib.create_material_expression_in_function
        else:
            self.mat = tools.create_asset(name, folder, u.Material, u.MaterialFactoryNew())
            self.create = lib.create_material_expression
        assert self.mat, path

    def node(self, kind, **kwargs):
        obj = self.create(self.mat, kind)
        for name, value in kwargs.items():
            obj.set_editor_property(name, value)
        return obj

    def texcoord(self, index):
        return self.node(u.MaterialExpressionTextureCoordinate, coordinate_index=index)

    def vector(self, name, *values):
        return self.node(u.MaterialExpressionVectorParameter, parameter_name=name,
                         default_value=u.LinearColor(*values))

    def scalar(self, name, default=1):
        return self.node(u.MaterialExpressionScalarParameter, parameter_name=name, default_value=default)

    def constant(self, value):
        return self.node(u.MaterialExpressionConstant, r=value)

    def mask(self, node, channels):
        mask = self.node(u.MaterialExpressionComponentMask, **{ch:ch in channels for ch in 'rgba'})
        assert lib.connect_material_expressions(node, '', mask, '')
        return mask

    def interp(self, node):
        value = self.node(u.MaterialExpressionVertexInterpolator)
        assert lib.connect_material_expressions(node, '', value, 'VS')
        return value

    def texture(self, texture):
        return self.node(u.MaterialExpressionTextureObject, texture=texture,
                         sampler_type=u.MaterialSamplerType.SAMPLERTYPE_MASKS)

    def custom(self, filename, out=3, **inputs):
        code = (sources / filename).read_text() if filename.endswith('.hlsl') else filename
        node = self.node(u.MaterialExpressionCustom, code=code,
                         output_type=getattr(u.CustomMaterialOutputType, f'CMOT_FLOAT{out}'))
        pins = []
        for name in inputs:
            pin = u.CustomInput()
            pin.set_editor_property('input_name', name)
            pins.append(pin)
        node.set_editor_property('inputs', pins)
        for name, value in inputs.items():
            src, pin = value if isinstance(value, tuple) else (value, '')
            assert lib.connect_material_expressions(src, pin, node, name), (name, pin)
        return node

    def connect(self, node, target, pin=''):
        assert lib.connect_material_property(node, pin, target), target

    def finish(self):
        lib.layout_material_expressions(self.mat)
        lib.recompile_material(self.mat)
        return save(self.mat)


    def binary(self, kind, a, b):
        node = self.node(kind)
        assert lib.connect_material_expressions(a,'',node,'A')
        assert lib.connect_material_expressions(b,'',node,'B')
        return node

    def instance_point(self, local):
        spaces = u.MaterialPositionTransformSource
        point = self.node(u.MaterialExpressionTransformPosition,
                          transform_source_type=spaces.TRANSFORMPOSSOURCE_INSTANCE,
                          transform_type=spaces.TRANSFORMPOSSOURCE_TRANSLATED_WORLD)
        assert lib.connect_material_expressions(local,'',point,'')
        return point


def blade_transition(g):
    uv, leaf, shape, anchor, goal, target, parent_uv = [g.texcoord(i) for i in range(7)]
    # Target the same camera-relative position as the incoming static mesh.
    # Match the instance translation in UE's vertex factory without adding
    # two very large absolute coordinates and then subtracting them again.
    root_local = g.custom('return float3(Anchor.xy, -1.25);', Anchor=anchor)
    parent = g.instance_point(g.custom('return float3(Goal.xy, Next.x);', Goal=goal, Next=target))
    relative = g.node(u.MaterialExpressionWorldPosition,
                      world_position_shader_offset=u.WorldPositionIncludedOffsets.WPT_CAMERA_RELATIVE)
    root_offset = g.binary(u.MaterialExpressionSubtract, g.instance_point(root_local), relative)
    parent_offset = g.binary(u.MaterialExpressionSubtract, parent, relative)
    root = g.binary(u.MaterialExpressionAdd, g.node(u.MaterialExpressionWorldPosition), root_offset)
    eye = g.node(u.MaterialExpressionCameraPositionWS)
    d = g.binary(u.MaterialExpressionSubtract, g.node(u.MaterialExpressionObjectPositionWS), eye)
    radius = g.node(u.MaterialExpressionScalarParameter, parameter_name='GrassProjectionRadius',
                    default_value=0, use_custom_primitive_data=True, primitive_data_index=0)
    gpu = g.node(u.MaterialExpressionScalarParameter, parameter_name='GrassGpuLodFactor',
                 default_value=0, use_custom_primitive_data=True, primitive_data_index=1)
    dry = g.node(u.MaterialExpressionPerInstanceCustomData, data_index=0, const_default_value=.4)
    state = g.custom('BladeTransition.hlsl', out=4, BladeUV=uv, ParentUV=parent_uv, Next=target, Leaf=leaf, Dry=dry,
                     InstanceVector=d, Radius=radius, GpuFactor=gpu, Fade=g.node(u.MaterialExpressionPerInstanceFadeAmount))
    return state, leaf, shape, root, root_offset, parent_offset, eye, dry


def blade_material(seasonal=False):
    g = Graph('/GrassEngine/Valley', 'M_Sedge') if seasonal else Graph('/GrassEngine/Meadow', 'M_Blade')
    g.mat.set_editor_property('two_sided', True)
    g.mat.set_editor_property('shading_model', u.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
    g.mat.set_editor_property('used_with_instanced_static_meshes', True)
    g.mat.set_editor_property('dithered_lod_transition', True)
    state, leaf, shape, root, root_offset, parent_offset, eye, dry = blade_transition(g)
    uv = g.mask(state, 'rg')
    limit = g.node(u.MaterialExpressionPerInstanceCustomData, data_index=1, const_default_value=45)
    tint = g.custom('BladeColor.hlsl', BladeUV=uv, Leaf=leaf, Shape=shape, Dry=dry)
    if seasonal:
        tint = g.custom('Sedge.hlsl', Pigment=tint, Leaf=leaf, BladeUV=uv, Dry=dry, Year=g.scalar('Season'))
    color = g.interp(tint)
    shaded = g.custom('BladeDetail.hlsl', Pigment=color, BladeUV=g.interp(uv))
    g.connect(shaded, prop.MP_BASE_COLOR)
    trans = g.custom('return Pigment * float3(0.48,0.59,0.41);', Pigment=color)
    g.connect(trans, prop.MP_SUBSURFACE_COLOR)
    g.connect(g.node(u.MaterialExpressionConstant, r=.72), prop.MP_ROUGHNESS)
    g.connect(g.node(u.MaterialExpressionConstant, r=.22), prop.MP_SPECULAR)
    # Interpolate the final direction across each face, so redundant vertices
    # in the collapsing mesh agree with the surviving ones at both edges.
    g.mat.set_editor_property('tangent_space_normal', False)
    normal = g.custom("""
        float3 n = lerp(float3(0,0,1), (ParentN*255.0-128.0)*(1.0/127.0), State.z);
        return mul(n, Parameters.TangentToWorld);
        """, ParentN=g.node(u.MaterialExpressionVertexColor), State=state)
    g.connect(g.interp(normal), prop.MP_NORMAL)
    wind = g.vector('Breeze', .9524, .3048, 1, 1)
    contact = g.vector('Contact', 0, 0, 0, 0)
    previous = g.vector('PreviousContact', 0, 0, 0, 0)
    trail = g.vector('Trail', 0, 0, 0, 0)
    last_trail = g.vector('PreviousTrail', 0, 0, 0, 0)

    def motion_value(pin, now=contact, before=previous):
        switch = g.node(u.MaterialExpressionPreviousFrameSwitch)
        assert lib.connect_material_expressions(now, pin, switch, 'Current Frame')
        assert lib.connect_material_expressions(before, pin, switch, 'Previous Frame')
        return switch

    offset = g.custom('BladeMotion.hlsl', State=state, Leaf=leaf, Shape=shape, Root=root,
                      RootOffset=root_offset, ParentOffset=parent_offset, OffsetLimit=limit, Eye=eye,
                      Seconds=g.node(u.MaterialExpressionTime),
                      Flow=wind, Rate=(wind,'A'), Touch=motion_value(''), TouchRadius=motion_value('A'),
                      Sweep=motion_value('',trail,last_trail))
    g.connect(offset, prop.MP_WORLD_POSITION_OFFSET)
    return g.finish()


def grass_cover(bed):
    g = Graph('/GrassEngine/Meadow', 'MF_GrassCover', function=True)
    g.mat.set_editor_property('expose_to_library', True)
    g.mat.set_editor_property('library_categories_text', ['Grass Engine'])
    g.mat.set_editor_property('description', 'Blend distant grass into planted ground as blades recede.')
    def pin(index, name, tooltip, *value):
        dtype = u.FunctionInputType
        preview = u.Vector4f()
        for axis, v in zip('xyz',value):
            preview.set_editor_property(axis,v)
        return g.node(u.MaterialExpressionFunctionInput, input_name=name,
                      input_type=dtype.FUNCTION_INPUT_VECTOR3 if len(value)==3 else dtype.FUNCTION_INPUT_SCALAR,
                      sort_priority=index, description=tooltip, use_preview_value_as_default=index!=0,
                      preview_value=preview)
    color = g.custom('GrassCover.hlsl',
        Soil=pin(0, 'Soil', 'Ground base color in linear RGB.', .04, .032, .015),
        Planting=pin(1, 'Planting', 'Mask or Landscape layer. Zero leaves the ground untouched.', 1.),
        CullCm=pin(2, 'CullCm', 'Match the Grass Field Cull Distance in centimetres.', 7200.),
        FarColor=pin(3, 'FarColor', 'Average linear grass color. Use Soil to preserve an existing tint.', .077, .12, .033),
        Rim=pin(4, 'Rim', 'Optional fade into the same detail at a physical field edge.', 0.),
        Bed=g.texture(bed), Eye=g.node(u.MaterialExpressionCameraPositionWS),
        Pos=g.node(u.MaterialExpressionWorldPosition))
    output = g.node(u.MaterialExpressionFunctionOutput, output_name='Ground')
    assert lib.connect_material_expressions(color, '', output, '')
    lib.layout_material_function_expressions(g.mat)
    lib.update_material_function(g.mat)
    return save(g.mat)


def soil_material(cover):
    g = Graph('/Game', 'M_Soil')
    g.mat.set_editor_property('two_sided', True)
    mountain = g.texcoord(2)
    base = g.custom('Soil.hlsl', Patch=g.texcoord(1), Mountain=mountain,
                    Eye=g.node(u.MaterialExpressionCameraPositionWS),
                    Pos=g.node(u.MaterialExpressionWorldPosition))
    planting = g.custom('return 1.-saturate(Mountain.x);', out=1, Mountain=mountain)
    rim = g.custom('return smoothstep(34.,42.5,max(abs(UV.x),abs(UV.y)));', out=1, UV=g.texcoord(0))
    call = g.node(u.MaterialExpressionMaterialFunctionCall)
    assert call.set_material_function(cover)
    for name, value in dict(Soil=base, Planting=planting, CullCm=g.constant(12000.), FarColor=base, Rim=rim).items():
        assert lib.connect_material_expressions(value, '', call, name), name
    g.connect(call, prop.MP_BASE_COLOR, 'Ground')
    g.connect(g.node(u.MaterialExpressionConstant, r=.94), prop.MP_ROUGHNESS)
    g.connect(g.node(u.MaterialExpressionConstant, r=.09), prop.MP_SPECULAR)
    return g.finish()


def mask_material(name, value):
    g = Graph('/Game', name)
    g.mat.set_editor_property('two_sided', True)
    g.mat.set_editor_property('dithered_lod_transition', value > 0.0)
    g.mat.set_editor_property('used_with_instanced_static_meshes', True)
    g.mat.set_editor_property('shading_model', u.MaterialShadingModel.MSM_UNLIT)
    g.connect(g.node(u.MaterialExpressionConstant, r=value), prop.MP_EMISSIVE_COLOR)
    if value > 0:
        state, _, _, _, anchor, target, _, _ = blade_transition(g)
        g.connect(g.custom('return lerp(ParentOffset*State.z, RootOffset, 1.0-State.w);',
                           ParentOffset=target, RootOffset=anchor, State=state), prop.MP_WORLD_POSITION_OFFSET)
    return g.finish()



def stone_contacts(g, base, xy, grain):
    area = g.vector('StoneArea',0,0,0,0)
    shade = g.node(u.MaterialExpressionTextureObjectParameter, texture=grain, parameter_name='StoneShade',
                   sampler_type=u.MaterialSamplerType.SAMPLERTYPE_MASKS)
    return g.custom('StoneContacts.hlsl',Base=base,LocalXY=xy,Area=area,Period=(area,'A'),Shade=shade,
                    Eye=g.node(u.MaterialExpressionCameraPositionWS),Pos=g.node(u.MaterialExpressionWorldPosition))


def floodplain(grain, bed, crag):
    g = Graph('/GrassEngine/Valley', 'M_Floodplain')
    density = g.node(u.MaterialExpressionVertexColor)
    packed = g.custom('Floodplain.hlsl', out=4, GroundUV=g.texcoord(0), Bank=g.texcoord(1), Crag=g.texture(crag),
                      Bed=g.texture(bed), RootArea=(density,'A'), GrassEnd=g.scalar('GrassEndMetres',71.5),
                      Slope=g.texcoord(2), Cover=g.texcoord(3), Grain=g.texture(grain),
                      Crowns=density, Altitude=g.scalar('SnowLine',174), Ranges=g.scalar('Montane',0),
                      Year=g.scalar('Season'), Eye=g.node(u.MaterialExpressionCameraPositionWS),
                      Pos=g.node(u.MaterialExpressionWorldPosition))
    g.connect(stone_contacts(g,g.mask(packed,'rgb'),g.texcoord(0),grain),prop.MP_BASE_COLOR)
    bump = g.custom("""
        float2 p = GroundUV*100.0;
        float2 dx = ddx(p), dy = ddy(p);
        float det = dx.x*dy.y - dy.x*dx.y;
        float2 gradient = float2(ddy(H)*dx.y-ddx(H)*dy.y,ddx(H)*dy.x-ddy(H)*dx.x);
        float2 slope = sign(det)*gradient/(abs(det)+0.0001);
        return normalize(float3(clamp(slope,-.65,.65),1));
        """, GroundUV=g.texcoord(0), H=g.mask(packed, 'a'))
    g.connect(bump, prop.MP_NORMAL)
    g.connect(g.custom('return .36+.56*smoothstep(-.12,.53,Bank.x);',out=1,Bank=g.texcoord(1)), prop.MP_ROUGHNESS)
    g.connect(g.constant(.19), prop.MP_SPECULAR)
    return g.finish()


def cloud_assets():
    cells = save(baker.bake_cloud_cells())
    g = Graph('/GrassEngine/Valley', 'M_CloudLab')
    g.mat.set_editor_property('material_domain', u.MaterialDomain.MD_VOLUME)
    g.mat.set_editor_property('used_with_volumetric_cloud', True)
    g.mat.set_editor_property('blend_mode', u.BlendMode.BLEND_ADDITIVE)

    def volume(name):
        return g.node(u.MaterialExpressionTextureObjectParameter, texture=cells, parameter_name=name,
                      sampler_type=u.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)

    advanced = g.node(u.MaterialExpressionVolumetricAdvancedMaterialOutput,
                      ray_march_volume_shadow=False, multi_scattering_approximation_octave_count=0)
    seconds = g.custom('return T*Clock.x+Clock.y;', out=1, T=g.node(u.MaterialExpressionTime),
                       Clock=g.vector('Clock',1,0,0,0))
    common = dict(Cells=volume('Cells'), CloudField=volume('CloudField'), Seconds=seconds,
                  Span=g.vector('Span',11.6,7.5,11.6,0), Axis=g.vector('Axis',0,1,12,0),
                  NoiseOrigin=g.vector('NoiseOrigin',0,0,0,0), Band=g.vector('Band',1,2,0,0),
                  Optics=g.vector('Optics',36,1.38,1,0), ViewDir=g.node(u.MaterialExpressionCameraVectorWS))
    air = g.custom('CloudAir.hlsl', out=4, WorldCm=g.node(u.MaterialExpressionWorldPosition),
                   Anchor=g.vector('Anchor',0,0,2,0), Flow=g.vector('Flow',.36,.55,.32,0),
                   ShadowCm=(g.node(u.MaterialExpressionCloudSampleAttribute), 'ShadowSampleDistance'),
                   HighWisps=g.scalar('HighWisps',.55), **common)
    assert lib.connect_material_expressions(air, '', advanced, 'ConservativeDensity')
    cache = g.node(u.MaterialExpressionVolumetricAdvancedMaterialInput)
    out = g.custom('CloudLight.hlsl', out=4, SampleData=(cache, 'ConservativeDensity as Float4'),
                   CloudLight=volume('CloudLight'), LocalSun=g.vector('LocalSun',.6,.8,0,0),
                   SkyFill=g.vector('SkyFill',.32,.52,.83,0), SunKey=g.vector('SunKey',2.68,2.53,2.32,0),
                   Scatter=g.scalar('Scatter'), **common)
    g.connect(g.constant(0),prop.MP_BASE_COLOR)
    g.connect(g.mask(out,'rgb'),prop.MP_EMISSIVE_COLOR)
    g.connect(g.mask(out,'a'),prop.MP_SUBSURFACE_COLOR)
    g.finish()


def timber_material(pines):
    g = Graph('/GrassEngine/Valley', 'M_Timberline')
    g.mat.set_editor_property('two_sided', True)
    g.mat.set_editor_property('blend_mode',u.BlendMode.BLEND_MASKED)
    g.mat.set_editor_property('opacity_mask_clip_value',.34)
    stand = g.custom('Timberline.hlsl',out=4, UV=g.texcoord(0),Data=g.texcoord(1),
                     Pines=g.texture(pines),Year=g.scalar('Season'), End=g.scalar('TimberEnd',0),
                     Eye=g.node(u.MaterialExpressionCameraPositionWS),Pos=g.node(u.MaterialExpressionWorldPosition))
    g.connect(g.mask(stand,'rgb'),prop.MP_BASE_COLOR)
    g.connect(g.mask(stand,'a'),prop.MP_OPACITY_MASK)
    g.connect(g.custom('return float3(0,0,Side);',Side=g.node(u.MaterialExpressionTwoSidedSign)),prop.MP_NORMAL)
    g.connect(g.constant(.93),prop.MP_ROUGHNESS)
    g.connect(g.constant(.08),prop.MP_SPECULAR)
    return g.finish()


def tussock_material():
    g = Graph('/GrassEngine/Valley','M_Tussock')
    g.mat.set_editor_property('used_with_instanced_static_meshes',True)
    g.mat.set_editor_property('two_sided',True)
    g.mat.set_editor_property('shading_model',u.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
    uv,leaf=g.texcoord(0),g.texcoord(1)
    dry=g.node(u.MaterialExpressionPerInstanceCustomData,data_index=0,const_default_value=.5)
    tint=g.custom('BladeColor.hlsl',BladeUV=uv,Leaf=leaf,Shape=g.texcoord(2),Dry=dry)
    tint=g.custom('Sedge.hlsl',Pigment=tint,Leaf=leaf,BladeUV=uv,Dry=dry,Year=g.scalar('Season'))
    pigment=g.interp(g.custom('return Tint*(.65+.21*Leaf.y);',Tint=tint,Leaf=leaf))
    g.connect(pigment,prop.MP_BASE_COLOR)
    g.connect(g.custom('return C*float3(.41,.48,.32);',C=pigment),prop.MP_SUBSURFACE_COLOR)
    g.connect(g.constant(.84),prop.MP_ROUGHNESS)
    g.connect(g.constant(.16),prop.MP_SPECULAR)
    g.connect(g.custom('return float3(0,0,F);',F=g.node(u.MaterialExpressionTwoSidedSign)),prop.MP_NORMAL)
    lift=g.custom("""
        float3 toRoot=TransformLocalVectorToWorld(Parameters,-GetPositionInstanceSpace(Parameters));
        float d=distance(Eye,Pos+toRoot)*.01;
        float start=smoothstep(14+6*Dry,37+11*Leaf.y,d);
        float end=smoothstep(.02+.16*Leaf.x,.72+.22*Dry,Fade);
        return toRoot*(1-start*end);
        """, Eye=g.node(u.MaterialExpressionCameraPositionWS), Pos=g.node(u.MaterialExpressionWorldPosition),
        Fade=g.node(u.MaterialExpressionPerInstanceFadeAmount), Dry=dry, Leaf=leaf)
    g.connect(lift,prop.MP_WORLD_POSITION_OFFSET)
    return g.finish()


def fell_assets(grain, bed):
    shoots = u.load_asset('/GrassEngine/Valley/T_Shoots')
    tree_material('M_FellCrown',grain,shoots)
    tree_material('M_FellNeedles',grain,shoots)
    tree_material('M_FellBark',grain,shoots)
    herb_material('M_FellHerb')
    river_material(grain,loch=True)
    tuft = save(baker.bake_tussock(tussock_material()))
    assert baker.triangles(tuft,0)==20
    folder = '/GrassEngine/Valley'
    source = os.environ.get('GRASS_FELL_TILES')
    maps = {}
    for family, group in json.loads((sources/'HighlandTiles.json').read_text()).items():
        for detail, channels in enumerate([('Diffuse','Displacement'), ('nor_dx','arm')]):
            if channels[0] not in group:
                continue
            name = family + ('N' if detail else '')
            target = 'T_Fell'+name
            if source:
                paths = [str(Path(source)/group[ch]['file']) for ch in channels]
                maps[name] = save(baker.bake_fell_tile(target,*paths,bool(detail)))
            else:
                maps[name] = u.load_asset(folder+'/'+target)
            assert maps[name], target

    def finish(g, node, ground=False):
        pins = []
        for label, size in [('Micro',3),('Rough',1)]:
            pin = u.CustomOutput()
            pin.set_editor_property('output_name',label)
            pin.set_editor_property('output_type',getattr(u.CustomMaterialOutputType,f'CMOT_FLOAT{size}'))
            pins.append(pin)
        node.set_editor_property('additional_outputs',pins)
        colour = stone_contacts(g,node,g.texcoord(0),grain) if ground else node
        g.connect(colour,prop.MP_BASE_COLOR)
        g.connect(node,prop.MP_NORMAL,'Micro')
        g.connect(node,prop.MP_ROUGHNESS,'Rough')
        g.connect(g.constant(.13),prop.MP_SPECULAR)
        return g.finish()

    g = Graph(folder,'M_FellGround')
    colour = g.node(u.MaterialExpressionVertexColor)
    local = g.node(u.MaterialExpressionTransformPosition,
                   transform_source_type=u.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_TRANSLATED_WORLD,
                   transform_type=u.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_LOCAL)
    relative = g.node(u.MaterialExpressionWorldPosition,
                      world_position_shader_offset=u.WorldPositionIncludedOffsets.WPT_CAMERA_RELATIVE)
    assert lib.connect_material_expressions(relative,'',local,'')
    ground = g.custom('Highlands.hlsl', LocalCm=local, GroundUV=g.texcoord(0), Bank=g.texcoord(1),
                      Slope=g.texcoord(2), Cover=g.texcoord(3), Habitat=colour, Litter=(colour,'A'),
                      GrassEnd=g.scalar('GrassEndMetres',58),
                      Year=g.scalar('Season'), Eye=g.node(u.MaterialExpressionCameraPositionWS),
                      Pos=g.node(u.MaterialExpressionWorldPosition), Bed=g.texture(bed), Grain=g.texture(grain),
                      **{name:g.texture(tile) for name,tile in maps.items()})
    finish(g,ground,ground=True)
    g = Graph(folder,'M_FellRock')
    g.mat.set_editor_property('used_with_instanced_static_meshes',True)
    g.mat.set_editor_property('dithered_lod_transition',True)
    g.mat.set_editor_property('tangent_space_normal',False)
    position = g.node(u.MaterialExpressionWorldPosition)
    above = g.binary(u.MaterialExpressionSubtract,position,g.node(u.MaterialExpressionActorPositionWS))
    footing = g.interp(g.custom('return .01*GetPositionInstanceSpace(Parameters).z;',out=1))
    rock = g.custom('FellRock.hlsl', WorldCm=position, Above=above, Footing=footing,
                    SnowLine=g.scalar('SnowLine',1830), InvHeightScale=g.scalar('InvHeightScale',1),
                    Outer=g.interp(g.node(u.MaterialExpressionVertexNormalWS)), Face=g.texcoord(1),
                    Top=g.texcoord(2), Year=g.scalar('Season'), Grain=g.texture(grain),
                    Slate=g.texture(maps['Slate']),SlateN=g.texture(maps['SlateN']),
                    Strata=g.texture(maps['Strata']),StrataN=g.texture(maps['StrataN']))
    g.connect(g.custom("""
        float scale=smoothstep(.018,.76,Fade);
        float3 offset=TransformLocalVectorToWorld(Parameters,-GetPositionInstanceSpace(Parameters));
        return (1-scale)*offset;
        """,Fade=g.node(u.MaterialExpressionPerInstanceFadeAmount)),prop.MP_WORLD_POSITION_OFFSET)
    stone = finish(g,rock)
    for slot in range(12):
        mesh = save(baker.bake_fell_rock(slot,stone))
        counts = [baker.triangles(mesh,i) for i in range(3)]
        assert counts[0]>counts[1]>=counts[2]>0, (slot, counts)
        u.log(f'HIGHLANDS_ROCK {slot} {counts}')


def mountain_material(grain, crag):
    g = Graph('/GrassEngine/Valley', 'M_Mountain')
    relative = g.node(u.MaterialExpressionWorldPosition,
                      world_position_shader_offset=u.WorldPositionIncludedOffsets.WPT_CAMERA_RELATIVE)
    spaces = u.MaterialPositionTransformSource
    local = g.node(u.MaterialExpressionTransformPosition,
                   transform_source_type=spaces.TRANSFORMPOSSOURCE_TRANSLATED_WORLD,
                   transform_type=spaces.TRANSFORMPOSSOURCE_LOCAL)
    assert lib.connect_material_expressions(relative, '', local, '')
    diagonal = g.node(u.MaterialExpressionVertexColor)
    light = g.node(u.MaterialExpressionSkyAtmosphereLightDirection)
    sun = g.node(u.MaterialExpressionTransform,
                 transform_source_type=u.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_WORLD,
                 transform_type=u.MaterialVectorCoordTransform.TRANSFORM_LOCAL)
    assert lib.connect_material_expressions(light, '', sun, '')
    surface = g.custom('Mountain.hlsl', LocalCm=local, Slope=g.texcoord(0), Relief=g.texcoord(1),
                       Sun=sun, HorizonX=g.texcoord(2), HorizonY=g.texcoord(3),
                       Diagonal=diagonal, SW=(diagonal,'A'),
                       Crag=g.texture(crag), Grain=g.texture(grain), Year=g.scalar('Season'),
                       SnowLine=g.scalar('SnowLine',1830), TreeLine=g.scalar('TreeLine',1060),
                       Sandstone=g.scalar('Sandstone',0),
                       Eye=g.node(u.MaterialExpressionCameraPositionWS),Pos=g.node(u.MaterialExpressionWorldPosition),
                       Slab=g.texture(u.load_asset('/GrassEngine/Valley/T_FellSlate')),
                       SlabN=g.texture(u.load_asset('/GrassEngine/Valley/T_FellSlateN')),
                       Chips=g.texture(u.load_asset('/GrassEngine/Valley/T_FellShingle')),
                       ChipsN=g.texture(u.load_asset('/GrassEngine/Valley/T_FellShingleN')))
    normal = u.CustomOutput()
    normal.set_editor_property('output_name','Tangent')
    normal.set_editor_property('output_type',u.CustomMaterialOutputType.CMOT_FLOAT3)
    surface.set_editor_property('additional_outputs',[normal])
    xy = g.custom('return Position.xy*.01;',out=2,Position=local)
    g.connect(stone_contacts(g,surface,xy,grain),prop.MP_BASE_COLOR)
    g.connect(surface,prop.MP_NORMAL,'Tangent')
    g.connect(g.constant(.86),prop.MP_ROUGHNESS)
    g.connect(g.constant(.16),prop.MP_SPECULAR)
    return g.finish()


def river_material(grain,loch=False):
    g = Graph('/GrassEngine/Valley','M_FellWater' if loch else 'M_River')
    g.mat.set_editor_property('shading_model', u.MaterialShadingModel.MSM_SINGLE_LAYER_WATER)
    g.mat.set_editor_property('tangent_space_normal', False)
    water = g.node(u.MaterialExpressionSingleLayerWaterMaterialOutput)
    names = list(lib.get_material_expression_input_names(water))
    assert len(names)==4, names
    u.log('VALLEY_WATER ' + str(names))
    time = g.custom('return Speed*T;',out=1,Speed=g.scalar('Speed'),T=g.node(u.MaterialExpressionTime))
    inputs = dict(RiverUV=g.texcoord(0), Depth=g.texcoord(1), FlowXY=g.texcoord(2),
                  Shade=g.texcoord(3), Grain=g.texture(grain), Seconds=time)
    view = dict(Pos=g.node(u.MaterialExpressionWorldPosition),Eye=g.node(u.MaterialExpressionCameraPositionWS))
    if loch:
        waves = g.custom('Loch.hlsl',out=4,**view,RiverUV=inputs['RiverUV'],Depth=inputs['Depth'],
                         Grain=inputs['Grain'],Seconds=time,Breeze=g.vector('Breeze',.9524,.3048,1,1))
        normals = g.mask(waves,'rgb')
        roughness = g.mask(waves,'a')
        foam = g.custom('return .017+.21*(1-smoothstep(.02,.143,abs(Depth.x-.08)))*saturate(.61+8*N.x);',
                        out=1,Depth=inputs['Depth'],N=normals)
    else:
        normals = g.custom('Current.hlsl',**inputs,**view)
        foam = g.custom('Spindrift.hlsl',out=1,**inputs)
        roughness = g.custom('return .097+.42*Foam;',out=1,Foam=foam)
    g.connect(normals, prop.MP_NORMAL)
    g.connect(foam, prop.MP_OPACITY)
    g.connect(g.custom('return lerp(float3(.043,.083,.064),float3(.8,.88,.9),saturate(Foam*3));',Foam=foam),
              prop.MP_BASE_COLOR)
    g.connect(roughness,prop.MP_ROUGHNESS)
    g.connect(g.constant(.27),prop.MP_SPECULAR)
    behind = g.custom("""
        float2 p = RiverUV + N.xy*.26;
        float a = sin(dot(p,float2(13.1,-7.2))+Seconds*1.51);
        float b = sin(dot(p,float2(-8.1,17.4))+Seconds*2.14);
        float ray = pow(saturate(.5+.25*(a+b)),6);
        return float3(.92,.98,1)*(.94+.47*ray);
        """,RiverUV=inputs['RiverUV'],Seconds=inputs['Seconds'],N=normals)
    for pin, value in zip(names, (g.vector('Scattering',.0015,.0025,.0021,1),
                                  g.vector('Absorption',.0135,.0085,.0095,1),
                                  g.constant(.08),behind)):
        assert lib.connect_material_expressions(value,'',water,pin), pin
    return g.finish()


def herb_material(name='M_Herb'):
    g = Graph('/GrassEngine/Valley', name)
    g.mat.set_editor_property('two_sided', True)
    g.mat.set_editor_property('shading_model', u.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
    g.mat.set_editor_property('used_with_instanced_static_meshes', True)
    g.mat.set_editor_property('dithered_lod_transition', True)
    seed = g.node(u.MaterialExpressionPerInstanceCustomData, data_index=0, const_default_value=.6)
    part, leaf, flex, family = [g.texcoord(i) for i in range(4)]
    tint = g.custom('Herb.hlsl', Part=part,Leaf=leaf,Family=family,Year=g.scalar('Season'),Seed=seed)
    if name=='M_FellHerb':
        tint = g.custom("""
           float bracken = saturate(1-abs(Family.x-20));
           float mature = saturate((Year-.24)*1.31) * saturate(3-Year);
           float3 leaf = lerp(float3(.061,.031,.010),float3(.316,.122,.028),saturate(.72*Pin.x+.31*Tint));
           leaf *= (.26+.89*Pin.y)*(.63+.63*Tint);
           return lerp(C,leaf,bracken*mature*(.68+.31*Tint));
           """, C=tint, Year=g.scalar('Season'), Family=family, Pin=leaf, Tint=seed)
    color = g.interp(tint)
    g.connect(color,prop.MP_BASE_COLOR)
    g.connect(g.custom('return C*float3(.5,.55,.46);', C=color),prop.MP_SUBSURFACE_COLOR)
    g.connect(g.constant(.75),prop.MP_ROUGHNESS)
    g.connect(g.constant(.2),prop.MP_SPECULAR)
    g.connect(g.custom('return float3(0,0,FaceSign);', FaceSign=g.node(u.MaterialExpressionTwoSidedSign)),
              prop.MP_NORMAL)
    wind = g.vector('Breeze',.9524,.3048,1,1)
    pos = g.node(u.MaterialExpressionWorldPosition)
    motion = g.custom('TwigMotion.hlsl', Pos=pos, Eye=g.node(u.MaterialExpressionCameraPositionWS),
                      Flex=flex, Seed=seed, Family=family, Seconds=g.node(u.MaterialExpressionTime),
                      Flow=wind, Rate=(wind,'A'))
    g.connect(g.custom("""
        float size = smoothstep(.035+.12*Seed, .78+.22*Seed, Fade);
        float3 rootOffset = TransformLocalVectorToWorld(Parameters,-GetPositionInstanceSpace(Parameters));
        return lerp(rootOffset, Motion, size*(1.65-.65*size));
        """, Motion=motion, Seed=seed, Fade=g.node(u.MaterialExpressionPerInstanceFadeAmount)),
        prop.MP_WORLD_POSITION_OFFSET)
    return g.finish()


def tree_material(name, grain, atlas):
    g = Graph('/GrassEngine/Valley', name)
    crown = name in ('M_Crown','M_FellCrown','M_FellNeedles')
    rock = name=='M_Granite'
    g.mat.set_editor_property('used_with_instanced_static_meshes', True)
    g.mat.set_editor_property('dithered_lod_transition', True)
    bark, leaf, flex, family = [g.texcoord(i) for i in range(4)]
    variation, health, stage, wet = [g.node(u.MaterialExpressionPerInstanceCustomData, data_index=i,
                                           const_default_value=v) for i,v in enumerate([.42,.88,1.,.45])]
    life = g.interp(g.custom('return float4(Variation,Health,Stage,Wet);',out=4,
                             Variation=variation,Health=health,Stage=stage,Wet=wet))
    year = g.scalar('Season')
    pos = g.node(u.MaterialExpressionWorldPosition)
    if crown:
        g.mat.set_editor_property('two_sided', True)
        g.mat.set_editor_property('blend_mode',u.BlendMode.BLEND_MASKED)
        g.mat.set_editor_property('opacity_mask_clip_value',.42)
        g.mat.set_editor_property('shading_model',u.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
        texture = g.node(u.MaterialExpressionTextureSample,texture=atlas,
                         mip_value_mode=u.TextureMipValueMode.TMVM_MIP_BIAS,const_mip_value=-1,
                         sampler_type=u.MaterialSamplerType.SAMPLERTYPE_MASKS)
        surface = g.custom('return Texture2DSample(Grain,GrainSampler,UV*float2(6.4,8.3)+Life.x*.47);',
                           out=4,Grain=g.texture(grain),UV=bark,Life=life)
        color = g.custom('Crown.hlsl',Leaf=leaf,Atlas=texture,Life=life,Family=family,Year=year,Surface=surface)
        if name=='M_FellCrown':
            color = g.custom("""
                float lit = saturate(.61*Leaf.y+.32*Atlas.r+.45*Life.x-.44);
                float3 c = C*lerp(float3(.14,.163,.17),float3(.48,.54,.49),lit);
                return lerp(c,C,saturate(Year-2));
                """, C=color, Leaf=leaf, Life=life, Atlas=texture, Year=year)
        elif name=='M_FellNeedles':
            color = g.custom("""
                float occlusion = saturate(.74*Leaf.y+.4*Atlas.r+.34*Life.x-.39);
                float3 tint = lerp(float3(.29,.31,.31),float3(.78,.72,.64),occlusion);
                return lerp(C*tint,C,saturate(Year-2));
                """, C=color, Leaf=leaf, Life=life, Atlas=texture, Year=year)
        mask = g.custom('LeafMask.hlsl',out=1,Alpha=(texture,'A'),Twig=(texture,'G'),Pigment=(texture,'B'),Flex=flex,Life=life,Family=family,Year=year)
        g.connect(mask,prop.MP_OPACITY_MASK)
        g.connect(g.custom('return Color*float3(.39,.43,.33);',Color=color),prop.MP_SUBSURFACE_COLOR)
        g.connect(g.custom('return normalize(float3(1.49*(Atlas.r-.65)+.79*(Surface.a-.5),1.03*(Atlas.b-.47)+.64*(Surface.g-.5),FaceSign));',
                           Atlas=texture,Surface=surface,FaceSign=g.node(u.MaterialExpressionTwoSidedSign)),prop.MP_NORMAL)
    else:
        common = dict(Grain=g.texture(grain), Leaf=leaf, Life=life, Year=year,
                      UpZ=g.mask(g.node(u.MaterialExpressionPixelNormalWS),'b'))
        if rock:
            color = g.custom('Granite.hlsl',Pos=pos,**common)
        else:
            common['UpZ'] = g.mask(g.interp(g.node(u.MaterialExpressionVertexNormalWS)), 'b')
            bark_channels = g.custom('Bark.hlsl',out=4,BarkUV=bark,Family=family,**common)
            color = g.mask(bark_channels,'rgb')
            grain_normal = g.custom("""
                float2 dx=ddx(UV),dy=ddy(UV);
                float det=dx.x*dy.y-dy.x*dx.y;
                float2 slope=float2(ddy(H)*dx.y-ddx(H)*dy.y,ddx(H)*dy.x-ddy(H)*dx.x);
                slope*=.014*sign(det)/(abs(det)+.0000002);
                return normalize(float3(clamp(slope,-.72,.72),1));
                """,UV=bark,H=g.mask(bark_channels,'a'))
            g.connect(grain_normal,prop.MP_NORMAL)
    if not rock:
        wind = g.vector('Breeze',.9524,.3048,1,1)
        offset = g.custom('TwigMotion.hlsl', Pos=pos, Eye=g.node(u.MaterialExpressionCameraPositionWS),
                          Flex=flex, Seed=variation, Family=family, Seconds=g.node(u.MaterialExpressionTime),
                          Flow=wind, Rate=(wind,'A'))
        if name in ('M_FellNeedles','M_FellBark'):
            offset = g.custom("""
                float scale = smoothstep(.01,.82,Fade);
                float3 rootOffset = TransformLocalVectorToWorld(Parameters,-GetPositionInstanceSpace(Parameters));
                return lerp(rootOffset,Motion,scale);
                """, Motion=offset,Fade=g.node(u.MaterialExpressionPerInstanceFadeAmount))
        g.connect(offset,prop.MP_WORLD_POSITION_OFFSET)
    g.connect(color,prop.MP_BASE_COLOR)
    g.connect(g.constant(.79 if crown else .82),prop.MP_ROUGHNESS)
    g.connect(g.constant(.125 if crown else .18),prop.MP_SPECULAR)
    return g.finish()


def valley(spawn, meadow, fescue, bed):
    world = u.EditorLoadingAndSavingUtils.new_blank_map(False)
    atlas = save(baker.bake_atlas())
    grain = save(baker.bake_minerals())
    crag = save(baker.bake_crag_tile())
    fell_assets(grain,bed)
    materials = dict(soil=floodplain(grain,bed,crag),water=river_material(grain),material=blade_material(True))
    wood, crown, stone = [tree_material(name,grain,atlas) for name in ('M_Bark','M_Crown','M_Granite')]
    herbs = herb_material()
    materials.update(mountain_rock=mountain_material(grain,crag),timberline=timber_material(save(baker.bake_pine_tile())),
                     branches=wood,leaves=crown,granite=stone,wildflowers=herbs)
    library = []
    for slot in range(57):
        asset = save(baker.bake_specimen(slot,wood,crown,stone,herbs))
        counts = [baker.triangles(asset,i) for i in range(3)]
        assert counts[0]>counts[1]>counts[2]>0,(slot,counts)
        u.log(f'VALLEY_SPECIMEN {slot:02} {counts}')
        library.append(asset)
    field = spawn(u.RiverValley, (0,0,0))
    for name, value in dict(**materials, library=library, clump_mesh=meadow, flowering_mesh=fescue,
                            seed=1337, terrain_collision=False).items():
        field.set_editor_property(name,value)
    field.set_actor_label('River Valley')
    sun = spawn(u.DirectionalLight, (0,0,2600), pitch=-29, yaw=-13)
    sun.light_component.set_mobility(u.ComponentMobility.MOVABLE)
    sun.light_component.set_intensity(5.52)
    sun.light_component.set_light_color(u.LinearColor(1,.87,.68,1))
    sun.light_component.set_dynamic_shadow_distance_movable_light(4800)
    sun.light_component.set_dynamic_shadow_cascades(3)
    sun.light_component.set_shadow_distance_fadeout_fraction(.26)
    sun.light_component.set_light_source_angle(1.05)
    spawn(u.SkyAtmosphere, (0,0,0))
    sky = spawn(u.SkyLight, (0,0,240))
    sky.light_component.set_mobility(u.ComponentMobility.MOVABLE)
    sky.light_component.set_intensity(1.46)
    clouds = spawn(u.VolumetricCloud, (0,0,0)).get_component_by_class(u.VolumetricCloudComponent)
    clouds.set_view_sample_count_scale(.24)
    clouds.set_reflection_view_sample_count_scale(.13)
    clouds.set_shadow_view_sample_count_scale(.16)
    clouds.set_layer_bottom_altitude(2.0)
    mist = spawn(u.ExponentialHeightFog, (0,0,130))
    fog = mist.get_component_by_class(u.ExponentialHeightFogComponent)
    fog.set_fog_density(.015)
    fog.set_fog_height_falloff(.24)
    fog.set_fog_inscattering_color(u.LinearColor(.43,.56,.69,1))
    fog.set_start_distance(3650)
    spawn(u.PlayerStart, (-760,-1620,490), pitch=-8, yaw=72)
    if hasattr(u, 'RiverValleyGameMode'):
        world.get_world_settings().set_editor_property('default_game_mode',u.RiverValleyGameMode)
    assert u.EditorLoadingAndSavingUtils.save_map(world, '/Game/RiverValley')
    u.log('VALLEY_BAKE_PASS')


def build():
    world = u.EditorLoadingAndSavingUtils.new_blank_map(False)
    actors = u.get_editor_subsystem(u.EditorActorSubsystem)
    def spawn(cls, xyz, pitch=0, yaw=0):
        return actors.spawn_actor_from_class(cls, u.Vector(*xyz),
                                              u.Rotator(pitch=pitch, yaw=yaw, roll=0))

    material = blade_material()
    meadow = save(baker.bake_patch(material, False))
    fescue = save(baker.bake_patch(material, True))
    for mesh, expected in [(meadow, [648,240,84,20]), (fescue, [728,256,84,20])]:
        counts = [baker.triangles(mesh, level) for level in range(4)]
        assert counts == expected, counts
        u.log('GRASS_GEOMETRY ' + mesh.get_name() + ' ' + str(counts))
    bed = save(baker.bake_grass_tile())
    ground = save(baker.bake_ground(soil_material(grass_cover(bed))))
    mask_material('M_White', 4.0)
    mask_material('M_Black', 0.0)
    terrain = spawn(u.StaticMeshActor, (0,0,0))
    terrain.static_mesh_component.set_static_mesh(ground)
    terrain.set_actor_label('Hills')
    sun = spawn(u.DirectionalLight, (0,0,1200), pitch=-27, yaw=-50)
    sun.light_component.set_mobility(u.ComponentMobility.MOVABLE)
    sun.light_component.set_intensity(5.3)
    sun.light_component.set_light_color(u.LinearColor(1,.90,.75,1))
    sun.light_component.set_dynamic_shadow_distance_movable_light(1500)
    sun.light_component.set_dynamic_shadow_cascades(3)
    sun.light_component.set_shadow_distance_fadeout_fraction(.36)
    sun.light_component.set_light_source_angle(1.1)
    spawn(u.SkyAtmosphere, (0,0,0))
    sky = spawn(u.SkyLight, (0,0,220))
    sky.light_component.set_mobility(u.ComponentMobility.MOVABLE)
    sky.light_component.set_intensity(1.24)
    mist = spawn(u.ExponentialHeightFog, (0,0,130))
    fog = mist.get_component_by_class(u.ExponentialHeightFogComponent)
    fog.set_fog_density(.11)
    fog.set_fog_height_falloff(.10)
    fog.set_fog_inscattering_color(u.LinearColor(.36,.53,.67,1))
    fog.set_start_distance(1900)
    field = spawn(u.GrassField, (0,0,0))
    field.set_actor_label('Meadow • Grass Engine')
    for name,value in dict(clump_mesh=meadow, flowering_mesh=fescue, material=material,
                           surface=u.GrassSurface.DEMONSTRATION_HILLS, seed=1337,
                           extent=u.Vector2D(4250,4250), clump_count=54000, edge_fade=710,
                           cast_grass_shadows=True, cull_distance=12000, radius=70).items():
        field.set_editor_property(name,value)
    start = time.perf_counter()
    field.rebuild()
    elapsed = (time.perf_counter() - start)*1000
    count = field.get_patch_count()
    assert count == 54000, count
    spawn(u.PlayerStart, (-320,-1480,baker.height_at(-320,-1480)+110), pitch=-9, yaw=76)
    u.log(f'GRASS_BAKE {count} patches, {field.seed_heads.get_instance_count()} flowering, submit {elapsed:.2f} ms')
    assert u.EditorLoadingAndSavingUtils.save_map(world, '/Game/Meadow')
    valley(spawn,meadow,fescue,bed)
    u.log('GRASS_BAKE_PASS')


if '-HighlandsBake' in u.SystemLibrary.get_command_line():
    fell_assets(u.load_asset('/GrassEngine/Valley/T_Minerals'),u.load_asset('/GrassEngine/Valley/T_GrassBed'))
    grain = u.load_asset('/GrassEngine/Valley/T_Minerals')
    crag = u.load_asset('/GrassEngine/Valley/T_Crag')
    floodplain(grain,u.load_asset('/GrassEngine/Valley/T_GrassBed'),crag)
    mountain_material(grain,crag)
    timber_material(u.load_asset('/GrassEngine/Valley/T_Pines'))
    u.log('HIGHLANDS_BAKE_PASS')
elif '-CloudBake' in u.SystemLibrary.get_command_line():
    cloud_assets()
    u.log('CLOUD_BAKE_PASS')
elif '-MountainBake' in u.SystemLibrary.get_command_line():
    grain = u.load_asset('/GrassEngine/Valley/T_Minerals')
    crag = save(baker.bake_crag_tile())
    floodplain(grain,u.load_asset('/GrassEngine/Valley/T_GrassBed'),crag)
    mountain_material(grain,crag)
    timber_material(save(baker.bake_pine_tile()))
    u.log('MOUNTAIN_BAKE_PASS')
else:
    cloud_assets()
    build()
