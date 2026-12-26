import study
def test():
 for p,h,e in [(0,1,[]),(1,2,[(11,1,0,2)]),(1,3,[(11,1,2,2),(12,2,0,3)]),(5,2,[(11,5,0,2)])]:
  study.validate((12,65),10,p,13,h,e)
  study.validate((12,65),10,p,13,h,[],True)
 for p,h,e in [(0,2,[]),(2,1,[]),(5,3,[]),(-1,1,[]),(3,2,[]),(2,2,[(14,2,0,2)]),(1,3,[(11,1,3,2),(12,3,0,3)])]:
  try:study.validate((12,65),10,p,13,h,e)
  except ValueError:continue
  raise AssertionError
 print('Path tests passed')
test()
