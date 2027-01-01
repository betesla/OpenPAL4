import unittest
import weave


class WeaveTests(unittest.TestCase):
    def test_return_types_and_preamble(self):
        source = b'#define NOMINMAX\n#include <windows.h>\nnamespace n { float f(int &x){return 0;} void* p(){return 0;} void g(){return;} }\n'
        result, items, skipped = weave.weave(source, 'game/test.cpp')
        self.assertLess(result.index(b'#define NOMINMAX'), result.index(b'#include "core/mods/weave.h"'))
        self.assertLess(result.index(b'#include <windows.h>'), result.index(b'#include "core/mods/weave.h"'))
        f = next(i for i in items if i['signature'].startswith('n::f('))
        p = next(i for i in items if i['signature'].startswith('n::p('))
        self.assertTrue(f['resultTransform'])
        self.assertFalse(p['replace'])
        self.assertIn(('.result<float>(0)').encode(), result)
        self.assertFalse(skipped)

    def test_identity_alias_and_name_stability(self):
        one = b'int x(int a){return a;}'
        two = b'\nint x(int b){ return b+1; }'
        _, a, _ = weave.weave(one, 'game/a.cpp')
        _, b, _ = weave.weave(two, 'game/a.cpp')
        self.assertEqual(a[0]['autoId'], b[0]['autoId'])
        out, rows, _ = weave.weave(two, 'game/a.cpp', {b[0]['autoId']:'0123456789abcdef'})
        self.assertEqual(rows[0]['id'], '0123456789abcdef')
        self.assertEqual(rows[0]['autoId'], b[0]['autoId'])
        self.assertIn(b'0x0123456789abcdefULL', out)

    def test_original_comment_and_observe_constructor(self):
        src=b'// legacy \xff\nstruct X { X(int n) {} ~X() {} };\n'
        output, rows, skipped = weave.weave(src, 'game/a.cpp')
        self.assertIn(b'legacy \xff',output)
        self.assertEqual(len(rows),2)
        self.assertTrue(all(not row['replace'] for row in rows))
        self.assertEqual(skipped,[])

    def test_nested_lambda_not_instrumented(self):
        src=b'int f(int n){ auto x=[](){return 3;}; return n+x(); }'
        output, rows, _ = weave.weave(src, 'game/a.cpp')
        self.assertEqual(len(rows),1)
        self.assertIn(b'[](){return 3;}',output)

if __name__=='__main__': unittest.main()
