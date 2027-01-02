from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from check import settings

class ConfigTest(unittest.TestCase):
    def read(self, value):
        with TemporaryDirectory() as d:
            path=Path(d)/'settings.toml'
            path.write_text(value, encoding='utf-8')
            return settings(path)

    def test_flat(self):
        self.assertEqual(self.read("guest_network=false"), {"guest_network":False})

    def test_group(self):
        self.assertEqual(self.read("[guest]\nnetwork=false"), {"guest_network":False})

    def test_dotted(self):
        self.assertEqual(self.read("net.offline.sockets=false"), {"net_offline_sockets":False})

    def test_unrelated(self):
        self.assertEqual(self.read('note="guest_network"\n[unrelated]\nguest_network=false'), {})

    def test_ambiguous(self):
        with self.assertRaises(ValueError):
            self.read("guest_network=true\n[guest]\nnetwork=false")

    def test_wrong_type(self):
        with self.assertRaises(ValueError):
            self.read("guest_network=[]")

if __name__=='__main__':
    unittest.main()
