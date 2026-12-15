"""List original sprites referenced by shipped RML and sequence definitions.

OCR is a review aid: an empty result is not evidence that a sprite has no text.
Sequence frames are inventoried separately from static controls. Runtime-created
images, letters and cleaned skins outside these manifests need separate review.
Only manifest layouts are scanned, so optional comparison pages cannot inflate counts.
"""
import argparse
import hashlib
import json
from pathlib import Path
import xml.etree.ElementTree as ET
from PIL import Image
from layout_integrity import verify_layout_integrity


def audit(assets: Path, ocr_path: Path, text_free_reviews: Path | None = None):
    manifest=json.loads((assets/'manifest.json').read_text(encoding='utf-8'))
    layout_integrity_verified=verify_layout_integrity(assets, manifest)
    sprites=json.loads((assets/'sprite-map.json').read_text(encoding='utf-8'))
    by_file={value['file']:reference for reference,value in sprites.items()}
    hints={row['source']:row.get('text','').strip()
           for line in ocr_path.read_text(encoding='utf-8').splitlines()
           if (row:=json.loads(line))}
    uses={}
    pages=[]
    animation_bindings=[]
    source_layouts={}
    templates={}
    for row in manifest.get('templates',[]):
        path=assets/row['file']
        if not path.resolve().is_relative_to(assets.resolve()):raise ValueError('foreign audit template')
        definition=ET.parse(path).getroot();name=definition.get('name','')
        if definition.tag!='template' or not name or name in templates or definition.find('body') is None:
            raise ValueError('invalid or duplicate audit template')
        if hashlib.sha256(path.read_bytes()).hexdigest()!=row['sha256']:
            raise ValueError('changed audit template: '+name)
        templates[name]=(row['file'],definition.find('body'))
    template_uses=[]
    original_art=[]
    rich_images=[]
    for layout in manifest['layouts']:
        member=layout['rml']
        source_layouts.setdefault(layout.get('xml',Path(member).with_suffix('.xml').name),member)
        root=ET.parse(assets/member).getroot()
        body=root.find('body')
        rich_table=body.get('data-rich-source-table','') if body is not None else ''
        page_uses=[]
        def visit(node, owner='', stack=()):
            owner=node.get('data-name',owner)
            if node.tag=='template':
                name=node.get('src','')
                if name not in templates or name in stack:
                    raise ValueError('missing or cyclic audit template: '+name)
                template_uses.append({'layout':member,'control':owner,'template':name,'file':templates[name][0]})
                for child in templates[name][1]:visit(child,owner,stack+(name,))
                return
            if node.get('data-original-art')=='true':
                original_art.append({'layout':member,'control':owner,'variant':node.get('data-variant'),
                                     'status':node.get('data-review-status','unreviewed')})
            if node.get('data-rich-image-set'):
                if not rich_table or not node.get('data-rich-image-name'):
                    raise ValueError('rich image replacement requires source table and image identity')
                rich_images.append({'layout':member,'table':rich_table,
                    'source':'set:'+node.get('data-rich-image-set')+' image:'+node.get('data-rich-image-name'),
                    'text':''.join(node.itertext()).strip()})
            for attribute,layer_name in [('data-sequence','normal'),('data-hover-sequence','hover')]:
                if sequence:=node.get(attribute):
                    layer=next((child for child in node if not child.get('data-name') and
                                layer_name in child.get('class','').split()),None)
                    frames=[] if layer is None else [
                        {'index':frame.get('data-sequence-frame'),'src':frame.get('src','')}
                        for frame in layer.iter('img') if frame.get('data-sequence-frame') is not None]
                    animation_bindings.append({'layout':member,'control':owner,'attribute':attribute,
                                               'sequence':sequence,'frames':frames})
            if node.tag=='img' and (reference:=by_file.get(node.get('src',''))):
                entry={'layout':member,'control':owner}
                uses.setdefault(reference,[]).append(entry)
                page_uses.append(reference)
            for child in node:
                visit(child,owner,stack)
        visit(root)
        pages.append({'layout':member,'original_sprite_instances':len(page_uses),
                      'ocr_candidate_references':sorted({ref for ref in page_uses if hints.get(ref)})})
    reviewed=set()
    stale=[]
    sequence_uses={}
    sequence_indices={}
    for sequence in manifest.get('sequences',[]):
        for frame in ET.parse(assets/sequence['file']).getroot().findall('ImageFrame'):
            ref='set:'+frame.attrib['Imageset']+' image:'+frame.attrib['Image']
            if ref not in sprites:
                raise ValueError('sequence image missing from sprite manifest: '+ref)
            sequence_uses.setdefault(ref,[]).append({'sequence':sequence['name'],
                'index':frame.attrib['Index'],'duration':frame.attrib['Duration']})
            sequence_indices.setdefault(sequence['name'],set()).add(frame.attrib['Index'])
    review_scope=set(uses)|set(sequence_uses)
    if text_free_reviews:
        entries=json.loads(text_free_reviews.read_text(encoding='utf-8'))['entries']
        seen=set()
        for entry in entries:
            ref=entry['source']
            if ref in seen:
                raise ValueError('duplicate text-free review: '+ref)
            seen.add(ref)
            if ref not in review_scope:
                continue
            sprite=sprites[ref]
            with Image.open(assets/'layouts'/sprite['file']) as image:
                actual=hashlib.sha256(image.convert('RGBA').tobytes()).hexdigest()
            if actual != entry['pixel_sha256'] or actual != sprite.get('pixel_sha256'):
                stale.append(ref)
            else:
                reviewed.add(ref)
    candidates=[{'source':ref,'ocr_hint':hints[ref],'uses':uses[ref]}
                for ref in sorted(uses) if hints.get(ref) and ref not in reviewed]
    # These are structural binding receipts, not claims that arbitrary new art
    # is text-free. Rendering and the replacement artwork need their own proof.
    for binding in animation_bindings:
        indices=[frame['index'] for frame in binding['frames']]
        binding['complete_authored_frames']=bool(indices) and len(indices)==len(set(indices)) and set(indices)==sequence_indices.get(binding['sequence'])
        binding['unreviewed_original_frame_images']=sorted({by_file[frame['src']] for frame in binding['frames']
            if frame['src'] in by_file and by_file[frame['src']] not in reviewed})
    candidate_sequences={use['sequence'] for ref in set(sequence_uses)-reviewed for use in sequence_uses[ref]}
    source_consumers=[]
    source_map=assets/'source-map.json'
    if source_map.exists():
        for control in json.loads(source_map.read_text(encoding='utf-8')):
            for property_name,attribute in [('SegImage','data-sequence'),('HoverSegImage','data-hover-sequence')]:
                name=control.get('properties',{}).get(property_name)
                if name not in candidate_sequences:continue
                matches=[binding for binding in animation_bindings if binding['layout']==source_layouts.get(control['layout']) and
                         binding['control']==control['name'] and binding['attribute']==attribute and binding['sequence']==name]
                source_consumers.append({'source_layout':control['layout'],'control':control['name'],
                    'sequence':name,'property':property_name,'complete_authored_frames':len(matches)==1 and matches[0]['complete_authored_frames'],
                    'unreviewed_original_frame_images':matches[0]['unreviewed_original_frame_images'] if len(matches)==1 else None})
    return {'scope':__doc__.strip(),'layouts':len(pages),
            'asset_manifest_sha256':hashlib.sha256((assets/'manifest.json').read_bytes()).hexdigest(),
            'layout_style_hashes_verified':layout_integrity_verified,
            'rich_image_definitions':rich_images,
            'template_uses':template_uses,'retained_original_art_variants':original_art,
            'active_original_sprite_references':len(uses),
            'reviewed_text_free_sprite_references':len(set(uses)&reviewed),
            'text_free_reviews_with_changed_pixels':stale,
            'unreviewed_original_sprite_references':sorted(set(uses)-reviewed),
            'ocr_candidates_requiring_review':len(candidates),
            'full_text_migration_verified':False,'pages':pages,'candidates':candidates,
            'sequence_definitions':len(manifest.get('sequences',[])),
            'original_sequence_sprite_references':len(sequence_uses),
            'reviewed_text_free_sequence_sprite_references':len(set(sequence_uses)&reviewed),
            'unreviewed_original_sequence_sprite_references':sorted(set(sequence_uses)-reviewed),
            'sequence_candidates_requiring_review':[{'source':ref,'uses':sequence_uses[ref],
                'ocr_hint':hints.get(ref,'')} for ref in sorted(set(sequence_uses)-reviewed)],
            'animation_bindings':animation_bindings,
            'sequence_review_candidate_source_consumers':source_consumers}


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--assets',type=Path,required=True)
    parser.add_argument('--ocr',type=Path,required=True)
    parser.add_argument('--text-free-reviews',type=Path,
                        help='Manual no-text conclusions bound to exact RGBA pixel hashes; never proves runtime text complete')
    parser.add_argument('--output',type=Path,required=True)
    args=parser.parse_args()
    result=audit(args.assets,args.ocr,args.text_free_reviews)
    args.output.parent.mkdir(parents=True,exist_ok=True)
    args.output.write_text(json.dumps(result,ensure_ascii=False,indent=2),encoding='utf-8')
    print(json.dumps({k:result[k] for k in ('layouts','active_original_sprite_references',
                                          'ocr_candidates_requiring_review','sequence_definitions',
                                          'original_sequence_sprite_references',
                                          'reviewed_text_free_sequence_sprite_references',
                                          'full_text_migration_verified')}))
