"""Synthetic Eval/EvalBinary control-flow and allocation model; not Enforce measurement."""
import random
import unittest
from dataclasses import dataclass

@dataclass(frozen=True)
class Result:
    pos: tuple = (0,0,0)
    tangent_x: float = 0
    tangent_z: float = 0
    clamped: bool = False
    segment: int = 0


def eval_model(case, lazy, binary=False):
    trace = []
    allocs = 0
    cache = (case['cache_leg'],case['cache_segment'])
    def make_empty():
        nonlocal allocs
        allocs += 1
        return Result(clamped=True)
    if not lazy:
        empty = make_empty()
    trace.append('GetLeg')
    if not case['leg']:
        return (make_empty() if lazy else empty),cache,trace,allocs
    trace.append('GetLegPolyline')
    if not case['poly']:
        return (make_empty() if lazy else empty),cache,trace,allocs
    trace.append('LegLength')
    s=case['sLeg'];length=case['legLength']
    clamped=False
    if s<0:
        s=0;clamped=True
    if s>length:
        s=length;clamped=True
    trace.append('LegDir')
    p=case['from']+case['dir']*s
    trace.append('LegPolyLength')
    plen=case['polyLength']
    if p<0:
        p=0;clamped=True
    if p>plen:
        p=plen;clamped=True
    trace.append('FindSegmentBinary' if binary else 'FindSegmentCached')
    seg=case['binary_segment'] if binary else case['cached_segment']
    if not binary:
        cache=(case['legIndex'],seg)
    trace.append(('EvalSegment',case['legIndex'],p,seg,clamped))
    allocs+=1
    # Distinct controlled stub return; must be exactly forwarded, not regenerated.
    return Result((p,case['legIndex'],seg),case['dir'],0,clamped,seg),cache,trace,allocs


def baseline_case(**kwargs):
    result=dict(leg=True,poly=True,legIndex=2,from_=8,dir=1,sLeg=3,legLength=10,polyLength=20,cache_leg=1,cache_segment=4,binary_segment=5,cached_segment=6)
    result['from']=result.pop('from_');result.update(kwargs);return result


class RouteResultModel(unittest.TestCase):
    def compare(self, case, binary=False):
        a=eval_model(case,False,binary);b=eval_model(case,True,binary)
        self.assertEqual(a[:3],b[:3])
        if case['leg'] and case['poly']:
            self.assertEqual((a[3],b[3]),(2,1))
        else:
            self.assertEqual((a[3],b[3]),(1,1))
            self.assertEqual(b[0],Result(clamped=True))
        return b

    def test_invalid_leg_and_poly(self):
        for binary in (False,True):
            invalid=self.compare(baseline_case(leg=False),binary)
            self.assertEqual(invalid[2],['GetLeg'])
            missing=self.compare(baseline_case(poly=False),binary)
            self.assertEqual(missing[2],['GetLeg','GetLegPolyline'])
            self.assertEqual(missing[1],(1,4))

    def test_success_and_cache(self):
        self.assertEqual(self.compare(baseline_case(),False)[1],(2,6))
        self.assertEqual(self.compare(baseline_case(),True)[1],(1,4))

    def test_clamping_and_reversed_route(self):
        for kw in (dict(sLeg=-1),dict(sLeg=100),dict(dir=-1,sLeg=100),dict(polyLength=2),dict(dir=-1,sLeg=2)):
            for binary in (False,True):
                self.compare(baseline_case(**kw),binary)

    def test_seeded_case_parity(self):
        rng=random.Random(3)
        for _ in range(600):
            c=baseline_case(leg=rng.choice([True,True,False]),poly=rng.choice([True,True,False]),legIndex=rng.randrange(20),sLeg=rng.uniform(-50,100),legLength=rng.uniform(0,40),polyLength=rng.uniform(1,80),dir=rng.choice([-1,1]),cache_leg=rng.randrange(-1,20),cache_segment=rng.randrange(100),binary_segment=rng.randrange(100),cached_segment=rng.randrange(100))
            for binary in (False,True):self.compare(c,binary)

if __name__=='__main__':unittest.main()
