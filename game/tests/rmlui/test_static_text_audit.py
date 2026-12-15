import hashlib
import json
from pathlib import Path
import sys
import tempfile
import unittest
from PIL import Image

sys.path.insert(0,str(Path(__file__).resolve().parents[3]/'tools/ui/rmlui'))
from audit_static_text import audit


class StaticTextAuditTests(unittest.TestCase):
    def test_authored_frame_coverage_tracks_known_source_consumers_without_hiding_source_words(self):
        with tempfile.TemporaryDirectory() as folder:
            root=Path(folder);(root/'layouts').mkdir();(root/'sequences').mkdir()
            (root/'manifest.json').write_text(json.dumps({'layouts':[{'xml':'Page.xml','rml':'layouts/Page.rml'}],
                'sequences':[{'name':'hover','file':'sequences/hover.seqimage'}]}))
            (root/'sprite-map.json').write_text(json.dumps({'set:art image:word':{'file':'../sprites/word.tga'}}))
            (root/'sequences/hover.seqimage').write_text('<SequenceImage><ImageFrame Imageset="art" Image="word" Index="0" Duration="0.3"/></SequenceImage>')
            (root/'source-map.json').write_text(json.dumps([
                {'layout':'Page.xml','name':'Button','properties':{'HoverSegImage':'hover'}},
                {'layout':'Page.xml','name':'Other','properties':{'HoverSegImage':'hover'}}]))
            p=root/'layouts/Page.rml'
            p.write_text('<rml><div data-name="Button" data-hover-sequence="hover"><span class="hover"><img data-sequence-frame="0" src="../skins/blank.tga"/></span><span>live word</span></div><div data-name="Other"/></rml>')
            ocr=root/'ocr.jsonl';ocr.write_text('')
            result=audit(root,ocr);consumers=result['sequence_review_candidate_source_consumers']
            self.assertTrue(consumers[0]['complete_authored_frames'])
            self.assertEqual(consumers[0]['unreviewed_original_frame_images'],[])
            self.assertFalse(consumers[1]['complete_authored_frames'])
            self.assertEqual(result['unreviewed_original_sequence_sprite_references'],['set:art image:word'])
            self.assertFalse(result['full_text_migration_verified'])
            # Merely tagging an original word sprite as an authored frame is
            # still reported, and duplicate frame IDs are not complete coverage.
            p.write_text(p.read_text().replace('../skins/blank.tga','../sprites/word.tga'))
            self.assertEqual(audit(root,ocr)['animation_bindings'][0]['unreviewed_original_frame_images'],['set:art image:word'])
            p.write_text(p.read_text().replace('</span><span>','<img data-sequence-frame="0" src="../skins/blank.tga"/></span><span>',1))
            self.assertFalse(audit(root,ocr)['animation_bindings'][0]['complete_authored_frames'])

    def test_sequence_only_letters_are_not_hidden_by_empty_static_audit(self):
        with tempfile.TemporaryDirectory() as folder:
            root=Path(folder);(root/'sequences').mkdir();(root/'sprites').mkdir();(root/'layouts').mkdir()
            image=Image.new('RGBA',(2,2),(10,20,30,255));image.save(root/'sprites/blank.tga')
            digest=hashlib.sha256(image.tobytes()).hexdigest()
            # Review hashes cover sequence-only sprites using the same pixel
            # verification as static art. A different word frame stays pending.
            blank='set:art image:blank';word='set:art image:word'
            (root/'manifest.json').write_text(json.dumps({'layouts':[],
                'sequences':[{'name':'hover','file':'sequences/hover.seqimage'}]}))
            (root/'sprite-map.json').write_text(json.dumps({
                blank:{'file':'../sprites/blank.tga','pixel_sha256':digest},
                word:{'file':'../sprites/word.tga'}}))
            (root/'sequences/hover.seqimage').write_text('<SequenceImage>'
                '<ImageFrame Imageset="art" Image="blank" Index="0" Duration="0.5"/>'
                '<ImageFrame Imageset="art" Image="word" Index="1" Duration="0.5"/>'
                '</SequenceImage>')
            ocr=root/'ocr.jsonl';ocr.write_text('')
            reviews=root/'reviews.json';reviews.write_text(json.dumps({'entries':[
                {'source':blank,'pixel_sha256':digest}]}))
            result=audit(root,ocr,reviews)
            self.assertEqual(result['active_original_sprite_references'],0)
            self.assertEqual(result['reviewed_text_free_sprite_references'],0)
            self.assertEqual(result['original_sequence_sprite_references'],2)
            self.assertEqual(result['reviewed_text_free_sequence_sprite_references'],1)
            self.assertEqual(result['unreviewed_original_sequence_sprite_references'],[word])
            self.assertEqual(result['sequence_candidates_requiring_review'][0]['uses'][0]['index'],'1')
            self.assertFalse(result['full_text_migration_verified'])

    def test_sequence_frame_must_resolve_to_actual_sprite_metadata(self):
        with tempfile.TemporaryDirectory() as folder:
            root=Path(folder);(root/'sequences').mkdir()
            (root/'manifest.json').write_text(json.dumps({'layouts':[],
                'sequences':[{'name':'missing','file':'sequences/missing.seqimage'}]}))
            (root/'sprite-map.json').write_text('{}')
            (root/'sequences/missing.seqimage').write_text('<SequenceImage>'
                '<ImageFrame Imageset="art" Image="absent" Index="0" Duration="0.5"/>'
                '</SequenceImage>')
            ocr=root/'ocr.jsonl';ocr.write_text('')
            with self.assertRaisesRegex(ValueError,'sequence image missing'):
                audit(root,ocr)

    def test_manifest_scope_and_remaining_candidates(self):
        with tempfile.TemporaryDirectory() as folder:
            root=Path(folder)
            (root/'layouts').mkdir()
            (root/'manifest.json').write_text(json.dumps({'layouts':[{'rml':'layouts/Page.rml'}]}))
            (root/'sprite-map.json').write_text(json.dumps({
                'remaining':{'file':'../sprites/old.tga'},
                'replaced':{'file':'../sprites/replaced.tga'},
                'unknown':{'file':'../sprites/unknown.tga'}}))
            (root/'layouts/Page.rml').write_text('<rml><div data-name="Root"><button data-name="Button"><img src="../sprites/old.tga" /></button><img src="../skins/blank.tga" /><span>new text</span><img src="../sprites/unknown.tga" /></div></rml>')
            (root/'layouts/Review.rml').write_text('<rml><img src="../sprites/replaced.tga" /></rml>')
            ocr=root/'ocr.jsonl'
            ocr.write_text('\n'.join(json.dumps({'source':source,'text':text})
                                    for source,text in [('remaining','old'),('replaced','replaced'),('unknown','')]))
            result=audit(root,ocr)
            self.assertEqual(result['layouts'],1)
            self.assertEqual(result['active_original_sprite_references'],2)
            self.assertEqual(result['ocr_candidates_requiring_review'],1)
            self.assertEqual(result['candidates'][0]['uses'],[{'layout':'layouts/Page.rml','control':'Button'}])
            # Empty OCR and a migrated image never become a full-completion claim.
            self.assertFalse(result['full_text_migration_verified'])


    def test_manual_review_requires_current_pixels_and_manifest_hash(self):
        with tempfile.TemporaryDirectory() as folder:
            root=Path(folder)
            (root/'layouts').mkdir()
            (root/'sprites').mkdir()
            image=Image.new('RGBA',(2,2),(10,20,30,255))
            image.save(root/'sprites/art.tga')
            digest=hashlib.sha256(image.tobytes()).hexdigest()
            (root/'manifest.json').write_text(json.dumps({'layouts':[{'rml':'layouts/Page.rml'}]}))
            sprite={'art':{'file':'../sprites/art.tga','pixel_sha256':digest}}
            (root/'sprite-map.json').write_text(json.dumps(sprite))
            (root/'layouts/Page.rml').write_text('<rml><img src="../sprites/art.tga" /></rml>')
            ocr=root/'ocr.jsonl';ocr.write_text(json.dumps({'source':'art','text':'false positive'}))
            review=root/'reviews.json';review.write_text(json.dumps({'entries':[{'source':'art','pixel_sha256':digest}]}))
            result=audit(root,ocr,review)
            self.assertEqual(result['reviewed_text_free_sprite_references'],1)
            self.assertEqual(result['ocr_candidates_requiring_review'],0)
            self.assertEqual(result['unreviewed_original_sprite_references'],[])
            self.assertFalse(result['full_text_migration_verified'])
            # A previous no-text conclusion must not hide newly changed art,
            # even if the converter metadata still has the old reviewed hash.
            image.putpixel((0,0),(255,255,255,255));image.save(root/'sprites/art.tga')
            changed=audit(root,ocr,review)
            self.assertEqual(changed['reviewed_text_free_sprite_references'],0)
            self.assertEqual(changed['text_free_reviews_with_changed_pixels'],['art'])
            self.assertEqual(changed['ocr_candidates_requiring_review'],1)
            self.assertEqual(changed['unreviewed_original_sprite_references'],['art'])
            # Updating only metadata also cannot carry the old review forward.
            sprite['art']['pixel_sha256']=hashlib.sha256(image.tobytes()).hexdigest()
            (root/'sprite-map.json').write_text(json.dumps(sprite))
            self.assertEqual(audit(root,ocr,review)['reviewed_text_free_sprite_references'],0)


class NativeTemplateAuditTests(unittest.TestCase):
    def fixture(self, root, body):
        (root/'layouts').mkdir();(root/'templates').mkdir()
        template='<template name="art"><head/><body>'+body+'</body></template>'
        (root/'templates/art.rml').write_text(template,encoding='utf-8')
        (root/'manifest.json').write_text(json.dumps({'layouts':[{'rml':'layouts/Page.rml'}],
            'templates':[{'name':'art','file':'templates/art.rml','sha256':hashlib.sha256(template.encode()).hexdigest()}]}))
        (root/'sprite-map.json').write_text(json.dumps({'old-word':{'file':'../sprites/word.tga'}}))
        (root/'layouts/Page.rml').write_text('<rml><body><div data-name="Image"><template src="art"/></div></body></rml>')
        (root/'ocr.jsonl').write_text('')

    def test_original_words_and_preserved_variants_cannot_hide_in_templates(self):
        with tempfile.TemporaryDirectory() as folder:
            root=Path(folder);self.fixture(root,'<img src="../sprites/word.tga"/><div data-variant="105" data-original-art="true" data-review-status="pending-transcription"/>')
            result=audit(root,root/'ocr.jsonl')
            self.assertEqual(result['unreviewed_original_sprite_references'],['old-word'])
            self.assertEqual(result['template_uses'][0]['control'],'Image')
            self.assertEqual(result['retained_original_art_variants'][0]['status'],'pending-transcription')
            self.assertFalse(result['full_text_migration_verified'])

    def test_missing_cyclic_and_changed_templates_fail_closed(self):
        for body in ('<template src="missing"/>','<template src="art"/>','changed'):
            with self.subTest(body=body),tempfile.TemporaryDirectory() as folder:
                root=Path(folder);self.fixture(root,body)
                if body=='changed':(root/'templates/art.rml').write_text('<template name="art"><head/><body/></template>')
                with self.assertRaises(ValueError):audit(root,root/'ocr.jsonl')

    def test_hidden_inline_definitions_are_bound_to_the_consuming_database_table(self):
        with tempfile.TemporaryDirectory() as folder:
            root=Path(folder)
            self.fixture(root,'<div data-rich-image-set="art" data-rich-image-name="word"><span>确认</span></div>')
            with self.assertRaisesRegex(ValueError,'requires source table'):
                audit(root,root/'ocr.jsonl')
            path=root/'layouts/Page.rml'
            path.write_text(path.read_text().replace('<body>','<body data-rich-source-table="Tutorial">'))
            result=audit(root,root/'ocr.jsonl')
            self.assertEqual(result['rich_image_definitions'],[
                dict(layout='layouts/Page.rml',table='Tutorial',source='set:art image:word',text='确认')])
            self.assertFalse(result['full_text_migration_verified'])


if __name__=='__main__':
    unittest.main()
