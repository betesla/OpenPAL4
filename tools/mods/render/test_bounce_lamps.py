import unittest
from check_bounce_lamps import inspect
class BounceAuditTests(unittest.TestCase):
 def row(self,shader,queries=0,hits=0,dynamic=0,contributions=2,proxy=0):
  return ("directional bounce requested=query shader="+shader+" draws=3 bouncePointLights=1 "
          +f"bouncePointQueries={queries} bouncePointOccluded={hits} bouncePointDynamic={dynamic} "
          +f"bouncePointContributions={contributions} bounceProxyOcclusions={proxy}")
 def test_query(self):
  x=inspect(self.row("rayQueryEXT",4,2,1),"query",True);self.assertEqual(x["sampledCounters"]["bouncePointDynamic"],1)
 def test_fallback(self):
  x=inspect(self.row("raster",proxy=3),"raster",True);self.assertEqual(x["sampledCounters"]["bounceProxyOcclusions"],3)
 def test_no_false_pass(self):
  for text,mode in [(self.row("raster",queries=1),"raster"),(self.row("raster",contributions=0),"raster"),(self.row("rayQueryEXT"),"query"),("directional bounce shader=raster gpu=unavailable","raster")]:
   with self.assertRaises(ValueError):inspect(text,mode)
 def test_impossible(self):
  with self.assertRaises(ValueError):inspect(self.row("rayQueryEXT",1,2),"query")
if __name__=="__main__":unittest.main()
