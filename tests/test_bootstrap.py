"""Check duplicate prevention and permission handling without writing to GitHub."""

from contextlib import redirect_stdout
from io import StringIO
import importlib.util
import json
from pathlib import Path
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location('bootstrap', ROOT / 'tools/bootstrap_github.py')
bootstrap = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(bootstrap)


class FakeGitHub:
    def __init__(self):
        self.entries = {name: [] for name in ('labels', 'milestones', 'issues', 'pulls')}
        self.writes = []

    def api(self, method, endpoint, payload=None, paginate=False):
        suffix = endpoint.removeprefix('repos/ningsishuzhuo/Qt-based-project')
        if not suffix:
            return {'permissions': {'push': True}, 'has_issues': True}
        if suffix == '/branches/chore%2Fqt-migration-bootstrap':
            return {'name': 'chore/qt-migration-bootstrap'}
        collection = suffix.split('?')[0].lstrip('/')
        if collection not in self.entries:
            raise AssertionError('Unexpected endpoint: ' + endpoint)
        if method == 'GET':
            self_assert = list(self.entries[collection])
            return [self_assert] if paginate else self_assert
        if method != 'POST':
            raise AssertionError('Unexpected write: ' + method)
        result = dict(payload)
        result['number'] = len(self.entries[collection]) + 1
        result['html_url'] = 'https://example.invalid/' + collection + '/' + str(result['number'])
        self.entries[collection].append(result)
        self.writes.append((collection, payload))
        return result


class BootstrapTest(unittest.TestCase):
    def setUp(self):
        self.plan = json.loads((ROOT / '.github/bootstrap/tasks.json').read_text(encoding='utf-8'))

    def test_second_apply_preserves_existing_items_and_assigns_no_members(self):
        fake = FakeGitHub()
        with patch.object(bootstrap, 'api', side_effect=fake.api), redirect_stdout(StringIO()):
            bootstrap.apply(self.plan)
            first_write_count = len(fake.writes)
            # Closed issues and merged PRs still count as existing records.
            fake.entries['issues'][0]['state'] = 'closed'
            fake.entries['pulls'][0]['state'] = 'closed'
            bootstrap.apply(self.plan)
        self.assertEqual(len(fake.writes), first_write_count)
        self.assertEqual(len(fake.entries['issues']), len(self.plan['tasks']))
        self.assertEqual(len(fake.entries['milestones']), 2)
        self.assertEqual(len(fake.entries['pulls']), 1)
        for collection, payload in fake.writes:
            self.assertNotIn('assignees', payload)
            self.assertNotIn('reviewers', payload)

    def test_unconfirmed_write_permission_stops_before_mutation(self):
        with patch.object(bootstrap, 'api', return_value={'permissions': {'push': False}}) as api:
            with self.assertRaisesRegex(RuntimeError, 'write permission'):
                bootstrap.apply(self.plan)
            self.assertEqual(api.call_count, 1)


if __name__ == '__main__':
    unittest.main()
