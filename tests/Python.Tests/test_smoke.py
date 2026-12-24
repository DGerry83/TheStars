import unittest

import thestars


class PackageSmokeTests(unittest.TestCase):
    def test_package_imports(self):
        self.assertIsNotNone(thestars.__doc__)
