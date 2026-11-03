#!/usr/bin/env python3
"""Create unassigned migration issues, milestones and a PR using existing gh auth."""

import argparse
import json
from pathlib import Path
import subprocess
import sys
from urllib.parse import quote, urlencode

ROOT = Path(__file__).resolve().parents[1]


def api(method, endpoint, payload=None, paginate=False):
    command = ['gh', 'api', '--method', method, endpoint]
    if paginate:
        command += ['--paginate', '--slurp']
    if payload is not None:
        command += ['--input', '-']
    result = subprocess.run(command, input=json.dumps(payload) if payload is not None else None,
                            text=True, capture_output=True)
    if result.returncode:
        raise RuntimeError(result.stderr.strip())
    return json.loads(result.stdout) if result.stdout.strip() else None


def all_items(endpoint):
    separator = '&' if '?' in endpoint else '?'
    pages = api('GET', endpoint + separator + 'per_page=100', paginate=True)
    return [item for page in pages for item in page]


def validate_plan(plan):
    ids = [task['id'] for task in plan['tasks']]
    if len(ids) != len(set(ids)):
        raise ValueError('Duplicate migration task IDs')
    milestone_titles = {entry['title'] for entry in plan['milestones']}
    labels = {entry['name'] for entry in plan['labels']}
    for task in plan['tasks']:
        if task['milestone'] not in milestone_titles or not set(task['labels']) <= labels:
            raise ValueError('Unknown milestone or label: ' + task['id'])


def apply(plan):
    repo = plan['repository']
    endpoint = 'repos/' + repo
    metadata = api('GET', endpoint)
    if not metadata.get('permissions', {}).get('push'):
        raise RuntimeError('GitHub API does not confirm repository write permission')
    if not metadata.get('has_issues'):
        raise RuntimeError('Issues are disabled; enable Issues in repository settings first')
    # Check prerequisites before any writes. Never create/reset branches here.
    api('GET', endpoint + '/branches/' + quote(plan['head_branch'], safe=''))
    labels = {entry['name'] for entry in all_items(endpoint + '/labels')}
    milestones = {entry['title']: entry['number'] for entry in
                  all_items(endpoint + '/milestones?state=all')}
    issues = [item for item in all_items(endpoint + '/issues?state=all')
              if 'pull_request' not in item]

    # Create the concrete reviewable PR first, preserving any existing PR.
    prs = all_items(endpoint + '/pulls?' + urlencode({
        'state': 'all', 'head': repo.split('/')[0] + ':' + plan['head_branch'],
        'base': plan['base_branch'],
    }))
    if prs:
        print('Existing PR: ' + prs[0]['html_url'])
    else:
        pr = api('POST', endpoint + '/pulls', {
            'title': plan['pr']['title'], 'body': plan['pr']['body'],
            'head': plan['head_branch'], 'base': plan['base_branch'],
        })
        print('Created PR: ' + pr['html_url'], flush=True)

    for label in plan['labels']:
        if label['name'] not in labels:
            api('POST', endpoint + '/labels', label)
    for entry in plan['milestones']:
        if entry['title'] not in milestones:
            result = api('POST', endpoint + '/milestones', entry)
            milestones[entry['title']] = result['number']
    for task in plan['tasks']:
        marker = '<!-- qt-migration:' + task['id'] + ' -->'
        existing = next((item for item in issues if marker in (item.get('body') or '')), None)
        if existing:
            print('Existing issue: ' + existing['html_url'])
            continue
        result = api('POST', endpoint + '/issues', {
            'title': task['title'],
            'body': marker + '\n\n' + task['body'] +
                    '\n\n成员邀请和个人分工暂缓，本任务保持未指派。',
            'labels': task['labels'], 'milestone': milestones[task['milestone']],
        })
        issues.append(result)
        print('Created issue: ' + result['html_url'], flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--apply', action='store_true', help='Perform GitHub writes')
    args = parser.parse_args()
    plan = json.loads((ROOT / '.github/bootstrap/tasks.json').read_text(encoding='utf-8'))
    validate_plan(plan)
    if not args.apply:
        print(json.dumps({'repository': plan['repository'],
                          'milestones': [m['title'] for m in plan['milestones']],
                          'unassigned_tasks': [t['title'] for t in plan['tasks']],
                          'pull_request': plan['pr']['title']}, ensure_ascii=False, indent=2))
        print('Dry run only. Use --apply after the branch is pushed and API access works.')
        return 0
    try:
        apply(plan)
    except (FileNotFoundError, RuntimeError) as error:
        print(str(error), file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
