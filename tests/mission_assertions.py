# SPDX-License-Identifier: GPL-3.0-or-later
"""Declarative assertions over one parsed mission_soak result.

Schema: {"schema":1,"assertions":[{"field":"end","op":"equals","value":"played"}]}
Supported fields are a fixed allow-list; values are never evaluated as code.
"""
import json


FIELDS = {
    'scenario': (str, type(None)),
    'end': (str,),
    'frames': (int,),
    'gone': (int,),
    'new': (int,),
    'tripped': (int,),
    'faults': (list,),
    'defeated': (list,),
    'triggers': (list,),
}
OPS = {'equals', 'at_least', 'at_most', 'contains', 'empty'}
COUNT_FIELDS = {'frames', 'gone', 'new', 'tripped'}
LIST_FIELDS = {'faults', 'defeated', 'triggers'}


def load(path):
    with open(path, encoding='utf-8') as stream:
        spec = json.load(stream)
    if not isinstance(spec, dict) or spec.get('schema') != 1 or not isinstance(spec.get('assertions'), list):
        raise ValueError('assertion schema must be version 1 with an assertions list')
    for i, item in enumerate(spec['assertions']):
        if not isinstance(item, dict) or item.get('field') not in FIELDS or item.get('op') not in OPS:
            raise ValueError('assertion %d has an unsupported field or operation' % i)
        if item['op'] == 'empty':
            if 'value' in item:
                raise ValueError('assertion %d: empty does not take a value' % i)
            if item['field'] not in LIST_FIELDS:
                raise ValueError('assertion %d: empty requires a list field' % i)
            continue
        if 'value' not in item:
            raise ValueError('assertion %d requires value' % i)
        field, op, value = item['field'], item['op'], item['value']
        if op in ('at_least', 'at_most'):
            if field not in COUNT_FIELDS or type(value) is not int:
                raise ValueError('assertion %d: %s requires an integer count field and integer value' % (i, op))
        elif op == 'contains':
            if field not in LIST_FIELDS or not isinstance(value, str):
                raise ValueError('assertion %d: contains requires a list field and string value' % i)
        elif op == 'equals':
            expected_types = FIELDS[field]
            if not isinstance(value, expected_types) or (int in expected_types and type(value) is not int):
                raise ValueError('assertion %d: equals value has the wrong type for %s' % (i, field))
    return spec


def evaluate(result, spec):
    failures = []
    for i, item in enumerate(spec['assertions']):
        field, op = item['field'], item['op']
        if field not in result or not isinstance(result[field], FIELDS[field]):
            failures.append('assertion %d: result field %s is missing or has the wrong type' % (i, field))
            continue
        actual = result[field]
        if field in COUNT_FIELDS and type(actual) is not int:
            failures.append('assertion %d: result field %s is not an integer count' % (i, field))
            continue
        expected = item.get('value')
        if op == 'equals':
            ok = actual == expected
        elif op == 'at_least':
            ok = actual >= expected
        elif op == 'at_most':
            ok = actual <= expected
        elif op == 'contains':
            ok = expected in actual
        else:
            ok = not actual
        if not ok:
            failures.append('assertion %d: %s %s %r (actual %r)' % (i, field, op, expected, actual))
    return failures
