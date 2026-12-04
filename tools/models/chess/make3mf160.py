# Build Bambu Studio projects from the user's own saved project (printer/plate/filament profiles
# exactly as their Bambu Studio wrote them), swapping in new meshes and adjusting process values.
import zipfile, json, struct, uuid, numpy as np, io
TPL='/root/.claude/uploads/cbde4662-9ebc-5726-95cc-db308ae2c0f8/c47f11a6-kage_stage_rect_hollow_border.3mf'
C='/home/user/vf1-recomp/build/exports/chess/160/'
def stl(p):
    d=open(p,'rb').read();n=struct.unpack('<I',d[80:84])[0]
    T=np.frombuffer(d[84:],np.dtype([('n','<3f4'),('v','<9f4'),('a','<u2')]),count=n)['v'].reshape(-1,3).astype(np.float64)
    V,inv=np.unique(T.round(5),axis=0,return_inverse=True); return V,inv.reshape(-1,3)
def objmodel(oid,V,F):
    vs='\n'.join(f'     <vertex x="{x:.5f}" y="{y:.5f}" z="{z:.5f}"/>' for x,y,z in V)
    ts='\n'.join(f'     <triangle v1="{a}" v2="{b}" v3="{c}"/>' for a,b,c in F)
    return f'''<?xml version="1.0" encoding="UTF-8"?>
<model unit="millimeter" xml:lang="en-US" xmlns="http://schemas.microsoft.com/3dmanufacturing/core/2015/02" xmlns:BambuStudio="http://schemas.bambulab.com/package/2021" xmlns:p="http://schemas.microsoft.com/3dmanufacturing/production/2015/06" requiredextensions="p">
 <metadata name="BambuStudio:3mfVersion">1</metadata>
 <resources>
  <object id="{oid}" p:UUID="{uuid.uuid4()}" type="model">
   <mesh>
    <vertices>
{vs}
    </vertices>
    <triangles>
{ts}
    </triangles>
   </mesh>
  </object>
 </resources>
 <build/>
</model>
'''
def build(out,objs,settings):
    z=zipfile.ZipFile(TPL); files={n:z.read(n) for n in z.namelist()}
    for n in ['3D/Objects/object_1.model','Metadata/layer_config_ranges.xml','Metadata/cut_information.xml','Metadata/plate_1.json']: files.pop(n,None)
    comps=[];items=[];ms=[];inst=[];asm=[];rels=[]
    for k,(name,path,px,py) in enumerate(objs,1):
        V,F=stl(path); lo,hi=V.min(0),V.max(0); c=(lo+hi)/2; V=V-c; hz=(hi-lo)[2]/2
        child=k; wrap=100+k; fn=f'3D/Objects/object_{k}.model'
        files[fn]=objmodel(child,V,F).encode()
        rels.append(f' <Relationship Target="/{fn}" Id="rel-{k}" Type="http://schemas.microsoft.com/3dmanufacturing/2013/01/3dmodel"/>')
        comps.append(f'''  <object id="{wrap}" p:UUID="{uuid.uuid4()}" type="model">
   <components>
    <component p:path="/{fn}" objectid="{child}" p:UUID="{uuid.uuid4()}" transform="1 0 0 0 1 0 0 0 1 0 0 0"/>
   </components>
  </object>''')
        items.append(f'  <item objectid="{wrap}" p:UUID="{uuid.uuid4()}" transform="1 0 0 0 1 0 0 0 1 {px} {py} {hz:.5f}" printable="1"/>')
        ms.append(f'''  <object id="{wrap}">
    <metadata key="name" value="{name}"/>
    <metadata key="extruder" value="1"/>
    <metadata face_count="{len(F)}"/>
    <part id="1" subtype="normal_part" uuid="{uuid.uuid4()}">
      <metadata key="name" value="{name}"/>
      <metadata key="matrix" value="1 0 0 0 0 1 0 0 0 0 1 0 0 0 0 1"/>
      <metadata key="source_file" value="{name}"/>
      <metadata key="source_object_id" value="0"/>
      <metadata key="source_volume_id" value="0"/>
      <mesh_stat face_count="{len(F)}" edges_fixed="0" degenerate_facets="0" facets_removed="0" facets_reversed="0" backwards_edges="0"/>
    </part>
  </object>''')
        inst.append(f'''    <model_instance>
      <metadata key="object_id" value="{wrap}"/>
      <metadata key="instance_id" value="0"/>
      <metadata key="identify_id" value="{500+k}"/>
    </model_instance>''')
        asm.append(f'   <assemble_item object_id="{wrap}" instance_id="0" transform="1 0 0 0 1 0 0 0 1 {px} {py} {hz:.5f}" offset="0 0 0" />')
    m=files['3D/3dmodel.model'].decode()
    a=m.index(' <resources>'); b=m.index('</model>')
    files['3D/3dmodel.model']=(m[:a]+' <resources>\n'+'\n'.join(comps)+'\n </resources>\n <build p:UUID="'+str(uuid.uuid4())+'">\n'+'\n'.join(items)+'\n </build>\n</model>\n').encode()
    files['3D/_rels/3dmodel.model.rels']=('<?xml version="1.0" encoding="UTF-8"?>\n<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">\n'+'\n'.join(rels)+'\n</Relationships>').encode()
    files['Metadata/model_settings.config']=('<?xml version="1.0" encoding="UTF-8"?>\n<config>\n'+'\n'.join(ms)+'''
  <plate>
    <metadata key="plater_id" value="1"/>
    <metadata key="plater_name" value=""/>
    <metadata key="locked" value="false"/>
    <metadata key="filament_map_mode" value="Auto For Flush"/>
    <metadata key="filament_maps" value="1"/>
    <metadata key="filament_volume_maps" value="0"/>
'''+'\n'.join(inst)+'\n  </plate>\n  <assemble>\n'+'\n'.join(asm)+'\n  </assemble>\n</config>\n').encode()
    ps=json.loads(files['Metadata/project_settings.config'])
    ps.update(settings)
    diff=set(filter(None,ps['different_settings_to_system'][0].split(';')))|set(k for k in settings if k not in('print_settings_id',))
    ps['different_settings_to_system'][0]=';'.join(sorted(diff))
    files['Metadata/project_settings.config']=json.dumps(ps,indent=4).encode()
    with zipfile.ZipFile(C+'projects/'+out,'w',zipfile.ZIP_DEFLATED) as o:
        for n,v in files.items(): o.writestr(n,v)
    print('->',out,[o[0] for o in objs])
BEST=dict(wall_generator='arachne',outer_wall_speed=['30'],inner_wall_speed=['80'],top_surface_speed=['50'],sparse_infill_speed=['100'],
  internal_solid_infill_speed=['80'],gap_infill_speed=['40'],small_perimeter_speed=['50%'],travel_speed=['700'],nozzle_temperature=['210'],retraction_length=['1.0'],retract_before_wipe=['70%'],
  outer_wall_acceleration=['1000'],inner_wall_acceleration=['2000'],top_surface_acceleration=['1000'],default_acceleration=['2500'],
  overhang_3_4_speed=['20'],overhang_4_4_speed=['10'],slow_down_layer_time=['10'],slow_down_min_speed=['10'],
  seam_position='back',seam_slope_type='all',precise_outer_wall='1',reduce_crossing_wall='1',
  wall_sequence='inner wall/outer wall',fuzzy_skin='none',enable_support='0')
fine=dict(BEST,layer_height='0.08',raft_layers='0',z_hop=['0.6'],brim_type='auto_brim',wall_loops='3',sparse_infill_density='20%',thick_bridges='0')
build('chess_160_PIECE_TEST.3mf',[('piece_test_6_160','%spiece_test_6_160.stl'%C,128,128)],fine)
build('chess_160_fit_test.3mf',[('fit_test_160','%sfit_test_160.stl'%C,128,128)],fine)
tilesset=dict(BEST,ironing_type='top',ironing_speed='30',ironing_flow='10%',layer_height='0.08',raft_layers='0',brim_type='auto_brim',wall_loops='3',sparse_infill_density='20%',thick_bridges='0')
for col,hexc in (('WHITE','#FFFFFF'),('BLACK','#3B3B3B')):
    build(f'chess_160_{col}_tiles.3mf',[(f'{col.lower()}_tiles_160','%stiles_32_160.stl'%C,128,128)],dict(tilesset,filament_colour=[hexc]))
    build(f'chess_160_{col}_pieces.3mf',[(f'{col.lower()}_pieces_160','%spieces_16_160.stl'%C,128,128)],dict(fine,filament_colour=[hexc]))
case=dict(BEST,layer_height='0.08',raft_layers='0',brim_type='auto_brim',wall_loops='3',sparse_infill_density='15%',thick_bridges='1',filament_colour=['#3B3B3B'])
build('chess_160_case_LID.3mf',[('box_lid_160','%sbox_lid_160.stl'%C,128,128)],dict(case,ironing_type='top',ironing_speed='30',ironing_flow='10%'))
build('chess_160_case_BASE.3mf',[('box_base_160','%sbox_base_160.stl'%C,128,128)],case)
build('chess_160_DRAWER.3mf',[('box_drawer_160','%sbox_drawer_160.stl'%C,128,128)],dict(case,elefant_foot_compensation='0.12',ironing_type='top',ironing_speed='30',ironing_flow='10%'))

build('chess_160_WHITE_full_plate.3mf',[('white_full_plate_160','%swhite_full_plate_160.stl'%C,128,128)],dict(fine,ironing_type='top',ironing_speed='30',ironing_flow='10%',filament_colour=['#FFFFFF']))

build('chess_160_BLACK_full_plate.3mf',[('black_full_plate_160','%swhite_full_plate_160.stl'%C,128,128)],dict(fine,ironing_type='top',ironing_speed='30',ironing_flow='10%',filament_colour=['#3B3B3B']))

build('chess_160_COVER.3mf',[('box_cover_160','%sbox_cover_160.stl'%C,128,128)],dict(BEST,layer_height='0.08',raft_layers='0',brim_type='auto_brim',wall_loops='3',sparse_infill_density='15%',filament_colour=['#3B3B3B']))

build('chess_160_PEG_TEST.3mf',[('peg_test_160','%speg_test_160.stl'%C,128,128)],dict(fine,filament_colour=['#3B3B3B']))
