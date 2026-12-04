import hashlib
from pathlib import Path
import struct
import sys
import unittest

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from pal4_dialog_voice_probe import buffer_digest, original_voice, original_voice_retained


class Memory:
    def __init__(self):
        self.data={}
    def put(self,p,data):
        self.data.update({p+i:b for i,b in enumerate(data)})
    def words(self,p,*values):
        self.put(p,struct.pack('<'+'I'*len(values),*values))
    def read(self,p,n,ida=False):
        return bytes(self.data.get(p+i,0) for i in range(n))


class VoiceProbeTests(unittest.TestCase):
    def test_decoded_bytes_compared_including_header_and_size(self):
        memory=Memory();memory.put(10,b'RIFFaudio')
        self.assertEqual(buffer_digest(memory,10,9),dict(decoded_bytes=9,
            sha256=hashlib.sha256(b'RIFFaudio').hexdigest()))
        for p,n in [(0,9),(10,0),(10,32*1024*1024+1)]:
            with self.assertRaises(ValueError):buffer_digest(memory,p,n)

    def test_original_uses_executor_voice_not_another_active_sample(self):
        m=Memory();m.words(0x93CCF4,1000);m.words(0x93CF08,2000)
        m.words(1036,7);m.words(2052,3000,3008);m.words(3000,4000,5000)
        m.words(4004,6);m.words(5004,7,6000,7000,1)
        m.words(5032,8000,9,32);m.put(8000,b'45259.mp3')
        m.words(6004,9000,4);m.put(9000,b'RIFF')
        result=original_voice(m)
        self.assertEqual(result['handle'],7)
        self.assertEqual(result['path'],'45259.mp3')
        self.assertEqual(result['sha256'],hashlib.sha256(b'RIFF').hexdigest())
        m.words(2056,3003)
        with self.assertRaisesRegex(ValueError,'collection'):original_voice(m)

    def test_no_retained_voice_does_not_pass_as_empty_equal_audio(self):
        m=Memory();m.words(0x93CCF4,1000);m.words(0x93CF08,2000)
        m.words(2052,3000,3000)
        with self.assertRaisesRegex(ValueError,'unique retained sample'):original_voice(m)

    def test_original_stop_retires_sample_without_clearing_numeric_handle(self):
        m=Memory();m.words(0x93CCF4,1000);m.words(0x93CF08,2000)
        m.words(1036,7);m.words(2052,3000,3004);m.words(3000,4000);m.words(4004,6)
        self.assertEqual(original_voice_retained(m),dict(handle=7,retained=False))
        m.words(4004,7)
        self.assertEqual(original_voice_retained(m),dict(handle=7,retained=True))


if __name__=='__main__':unittest.main()
