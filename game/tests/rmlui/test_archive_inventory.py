"""Synthetic index ancestry tests; no proprietary archive fixture required."""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[3]/'tools/ui/rmlui'))
from inventory_archive import resolve_entries


class ArchiveInventoryTests(unittest.TestCase):
    def test_same_leaf_in_distinct_directories(self):
        rows = [['1','0','directory','first'], ['2','0','directory','second'],
                ['3','1','file','same.png'], ['4','2','file','same.png']]
        self.assertEqual([e['path'] for e in resolve_entries(rows) if not e['directory']],
                         ['first/same.png','second/same.png'])

    def test_parent_order_is_irrelevant(self):
        rows = [['1','2','file','page.png'], ['2','3','directory','nested'],
                ['3','0','directory','parent']]
        self.assertIn('parent/nested/page.png', [e['path'] for e in resolve_entries(rows)])

    def test_ambiguous_and_broken_ancestry_rejected(self):
        for rows in ([['1','0','file','a'], ['1','0','file','b']],
                     [['1','2','directory','a'], ['2','1','directory','b']],
                     [['1','9','file','orphan']],
                     [['1','0','file','a'], ['2','1','file','child']],
                     [['1','0','file','SAME'], ['2','0','file','same']]):
            with self.subTest(rows=rows), self.assertRaises(ValueError):
                resolve_entries(rows)

    def test_unsafe_or_absent_names_rejected(self):
        for name in ('', '.', '..', '../escape', 'dir/file', r'dir\file', 'C:root', 'line\nnext', 'tab\tname', '\0'):
            with self.subTest(name=name), self.assertRaises(ValueError):
                resolve_entries([['1','0','directory',name]])

    def test_invalid_records_rejected(self):
        for row in (['1','0','unknown','name'], ['0','0','file','name'],
                    ['4294967296','0','file','name'], ['1','-1','file','name'], ['1']):
            with self.subTest(row=row), self.assertRaises(ValueError):
                resolve_entries([row])
