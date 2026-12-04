from pathlib import Path
import struct
import sys
import unittest

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from pal4_settings_voice import enable_dialogue_voice


class SettingsVoiceTests(unittest.TestCase):
    def data(self):
        return (struct.pack('<7I',5,1,2,3,4,5,6)+
                (struct.pack('<I',256)+b'0'*256)*2+
                struct.pack('<7I',1,7,0,2,1,1,1)+b'\0'+struct.pack('<2f',.5,.7)+b'tail')

    def test_only_validated_voice_byte_changes_and_other_settings_stay(self):
        source=self.data()
        changed,record=enable_dialogue_voice(source)
        self.assertEqual([i for i,(a,b) in enumerate(zip(source,changed)) if a!=b],[record['offset']])
        self.assertEqual(record,dict(offset=576,before=0,after=1))
        self.assertEqual(enable_dialogue_voice(changed)[0],changed)

    def test_invalid_or_truncated_settings_are_never_patched(self):
        source=self.data()
        for bad in [b'',source[:100],b'\0'*4+source[4:],source[:28]+b'\0'*4+source[32:],
                    source[:576]+b'\2'+source[577:]]:
            with self.subTest(size=len(bad)):
                with self.assertRaises(ValueError):enable_dialogue_voice(bad)


if __name__=='__main__':unittest.main()
