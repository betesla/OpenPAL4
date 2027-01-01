import unittest
from stage import trial_cards,WORKS
class Cards(unittest.TestCase):
    def test_data_driven_cards(self):
        cards=trial_cards();self.assertEqual(len(cards),5)
        self.assertEqual(len({x['slot'] for x in cards}),len(cards))
        for card in cards:self.assertIn(card['owner'],WORKS);self.assertTrue(card['title'])
        self.assertEqual([x['preview'] for x in cards if 'preview' in x],['106.png','107.png'])
if __name__=='__main__':unittest.main()
