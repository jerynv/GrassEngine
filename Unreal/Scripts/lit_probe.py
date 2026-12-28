"""Install the valley grass on the clump fixture in an isolated project only."""
from pathlib import Path
import unreal as u

project = Path(u.Paths.convert_relative_path_to_full(u.Paths.get_project_file_path()))
assert u.SystemLibrary.is_unattended() and '-GrassLitProbe' in u.SystemLibrary.get_command_line()
assert (project.parent/'.lit-probe').is_file() and project.name == 'Meadow.uproject'
assets = u.EditorAssetLibrary
assert not assets.does_asset_exist('/Game/M_White')
grass = assets.load_asset('/GrassEngine/Valley/M_Sedge')
assert grass
sample = u.AssetToolsHelpers.get_asset_tools().create_asset(
    'M_White', '/Game', u.MaterialInstanceConstant, u.MaterialInstanceConstantFactoryNew())
assert sample
lib = u.MaterialEditingLibrary
lib.set_material_instance_parent(sample, grass)
# In UE 5.8.3 the two editor setters return false even after applying the value.
# Read back the values actually used by the new material.
lib.set_material_instance_vector_parameter_value(sample, 'Breeze', u.LinearColor(1, 0, 0, 0))
lib.set_material_instance_scalar_parameter_value(sample, 'Season', 1.0)
lib.update_material_instance(sample)
breeze = lib.get_material_instance_vector_parameter_value(sample, 'Breeze')
assert (breeze.r, breeze.g, breeze.b, breeze.a) == (1, 0, 0, 0)
assert lib.get_material_instance_scalar_parameter_value(sample, 'Season') == 1
assert assets.save_loaded_asset(sample, only_if_is_dirty=False)
u.log('LIT_PROBE summer M_Sedge instance with stationary wind')
