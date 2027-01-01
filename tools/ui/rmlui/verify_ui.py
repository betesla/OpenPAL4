"""Verify generated layouts against the source archive export, independently."""
import argparse
import hashlib
import json
from pathlib import Path
from project_paths import RMLUI_ASSETS
import xml.etree.ElementTree as ET
from PIL import Image
from convert_ui import xml, numbers
from layout_integrity import verify_layout_integrity


def verify(source: Path, output: Path):
    manifest=json.loads((output/"manifest.json").read_text(encoding="utf-8"))
    verify_layout_integrity(output, manifest)
    controls=json.loads((output/"source-map.json").read_text(encoding="utf-8"))
    sprites=json.loads((output/"sprite-map.json").read_text(encoding="utf-8"))
    actual_layouts={p.name for p in (source/"layouts").iterdir() if p.suffix.lower()==".xml"}
    generated={row['xml'] for row in manifest['layouts']}
    assert actual_layouts<=generated,"missing original layout"
    assert generated-actual_layouts=={row['xml'] for row in manifest['layouts'] if row.get('authored')},"unaccounted extra layout"
    assert len({c["id"] for c in controls})==len(controls),"duplicate control identity"
    template_names=set()
    for template in manifest.get('templates',[]):
        path=output/template['file'];definition=ET.parse(path).getroot()
        assert definition.tag=='template' and definition.get('name')==template['name'],"native template identity mismatch"
        assert template['name'] not in template_names,"duplicate native template name"
        assert hashlib.sha256(path.read_bytes()).hexdigest()==template['sha256'],"changed native RmlUi template"
        template_names.add(template['name'])
    total=0
    for layout in manifest["layouts"]:
        # Check raw bytes. XML parsing hides CRLF, but the RmlUi text layout
        # counts an extra space before each such line break in vertical labels.
        rml = (output / layout["rml"]).read_bytes()
        assert b'\r\n' not in rml, f"Expected LF line endings in {layout['rml']}"
        if layout.get('authored'):
            assert layout['controls']==0,"project-authored page claimed original controls"
            continue
        path=source/"layouts"/layout["xml"]
        assert hashlib.sha256(path.read_bytes()).hexdigest()==layout["sha256"],"changed original XML"
        mapping=[c for c in controls if c["layout"]==layout["xml"]]
        # Names in this original corpus are unique within a page.
        by_name={c["name"]:c for c in mapping}
        assert len(by_name)==len(mapping),"ambiguous source name"
        rendered=ET.fromstring(rml)
        authored=(RMLUI_ASSETS/'layouts'/Path(layout['xml']).with_suffix('.rml')).is_file()
        rendered_names={node.get('data-name'):node for node in rendered.iter() if node.get('data-name')}
        assert len(rendered_names)==len([node for node in rendered.iter() if node.get('data-name')]),"duplicate rendered control identity"
        rendered_ids={n.get("id"):n for n in rendered.iter() if n.get("id")}
        rendered_parents={child.get("id"):parent.get("id") for parent in rendered.iter() for child in parent if child.get("id")}
        def walk(node,parent_size=(800.,600.),parent_id="",origin=(0.,0.)):
            nonlocal total
            record=by_name[node.get("Name")]
            props={p.get("Name"):p.get("Value","") for p in node.findall("Property")}
            assert props==record["properties"],"source properties lost"
            assert node.get("Type")==record["type"]
            assert record["parent_id"]==parent_id
            if "UnifiedAreaRect" in props:
                n=numbers(props["UnifiedAreaRect"],8)
                corners=[n[0]*parent_size[0]+n[1],n[2]*parent_size[1]+n[3],n[4]*parent_size[0]+n[5],n[6]*parent_size[1]+n[7]]
                box=[corners[0],corners[1],corners[2]-corners[0],corners[3]-corners[1]]
                assert all(abs(a-b)<1e-6 for a,b in zip(box,record["local_box"])),"geometry mismatch"
            box=record["local_box"]
            assert record['name'] in rendered_names,"missing generated source control"
            target=rendered_names[record['name']]
            if not authored:
                assert record["id"] in rendered_ids,"missing generated element"
                assert rendered_parents[record["id"]]==(parent_id or "canvas"),"RML hierarchy mismatch"
            assert target.get("data-name")==record["name"]
            expected_origin=[origin[0]+box[0],origin[1]+box[1]]
            assert all(abs(a-b)<1e-6 for a,b in zip(record["absolute_box"][:2],expected_origin))
            for child in node.findall("Window"):walk(child,(box[2],box[3]),record["id"],expected_origin)
            total+=1
        for window in xml(path).findall("Window"):walk(window)
        assert layout["controls"]==len(mapping)
    for reference,sprite in sprites.items():
        with Image.open(source/sprite["atlas"]) as atlas:
            x,y,w,h=sprite["region"]
            expected=atlas.convert("RGBA").crop((x,y,x+w,y+h))
            actual=Image.open(output/"layouts"/sprite["file"]).convert("RGBA")
            assert expected.size==actual.size and expected.tobytes()==actual.tobytes(),reference
            assert hashlib.sha256(actual.tobytes()).hexdigest()==sprite["pixel_sha256"]
    assert not [i for i in manifest["issues"] if i["kind"]=="unresolved_sprite"],"missing sprite resources"
    return {"status":"passed","layouts":len(actual_layouts),"generated_layouts":len(generated),"controls":total,"sprites":len(sprites),
            "scope":"Original XML metadata, sprite pixels and source control identities; authored layouts may reparent controls. Responsive geometry, gameplay and visual parity require separate tests."}


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__);p.add_argument("--source",type=Path,required=True);p.add_argument("--output",type=Path,required=True);p.add_argument("--receipt",type=Path)
    a=p.parse_args();result=verify(a.source,a.output)
    if a.receipt:a.receipt.parent.mkdir(parents=True,exist_ok=True);a.receipt.write_text(json.dumps(result,indent=2),encoding="utf-8")
    print(json.dumps(result))
