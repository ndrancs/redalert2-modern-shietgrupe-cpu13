# SPDX-License-Identifier: GPL-3.0-or-later
"""Offline contract test for mission_soak declarative assertion manifests."""
import json
import os
import tempfile
import unittest

import mission_assertions


class MissionAssertionsTest(unittest.TestCase):
    def fixture(self, spec):
        handle, path = tempfile.mkstemp(suffix='.json')
        os.close(handle)
        with open(path, 'w', encoding='utf-8') as stream:
            json.dump(spec, stream)
        self.addCleanup(lambda: os.path.exists(path) and os.unlink(path))
        return path

    def test_accepts_matching_scenario_result(self):
        spec = mission_assertions.load(self.fixture({'schema': 1, 'assertions': [
            {'field': 'scenario', 'op': 'equals', 'value': 'ALL01'},
            {'field': 'frames', 'op': 'at_least', 'value': 4000},
            {'field': 'faults', 'op': 'empty'},
            {'field': 'triggers', 'op': 'contains', 'value': 'not-allowed'},
        ]}))
        result = {'scenario': 'ALL01', 'frames': 4200, 'faults': [], 'triggers': ['not-allowed']}
        self.assertEqual([], mission_assertions.evaluate(result, spec))

    def test_rejects_wrong_mod_outcome(self):
        spec = mission_assertions.load(self.fixture({'schema': 1, 'assertions': [
            {'field': 'scenario', 'op': 'equals', 'value': 'ALL01'},
            {'field': 'frames', 'op': 'at_least', 'value': 4000},
            {'field': 'faults', 'op': 'empty'},
        ]}))
        result = {'scenario': 'ALL01', 'frames': 180, 'faults': ['assert failed']}
        self.assertEqual(2, len(mission_assertions.evaluate(result, spec)))

    def test_rejects_unknown_field_instead_of_ignoring_it(self):
        path = self.fixture({'schema': 1, 'assertions': [{'field': 'shell', 'op': 'equals', 'value': 'x'}]})
        with self.assertRaisesRegex(ValueError, 'unsupported field'):
            mission_assertions.load(path)

    def test_rejects_wrong_operand_type_before_runtime(self):
        path = self.fixture({'schema': 1, 'assertions': [
            {'field': 'frames', 'op': 'at_least', 'value': 'many'}]})
        with self.assertRaisesRegex(ValueError, 'integer count field'):
            mission_assertions.load(path)

    def test_rejects_non_object_document(self):
        path = self.fixture([])
        with self.assertRaisesRegex(ValueError, 'schema must be version 1'):
            mission_assertions.load(path)

    def test_empty_requires_a_list_field(self):
        path = self.fixture({'schema': 1, 'assertions': [
            {'field': 'frames', 'op': 'empty'}]})
        with self.assertRaisesRegex(ValueError, 'empty requires a list field'):
            mission_assertions.load(path)

    def test_rejects_boolean_as_frame_count(self):
        spec = mission_assertions.load(self.fixture({'schema': 1, 'assertions': [
            {'field': 'frames', 'op': 'at_least', 'value': 1}]}))
        self.assertEqual(1, len(mission_assertions.evaluate({'frames': True}, spec)))


if __name__ == '__main__':
    unittest.main()
