from metrics import *
import tempfile
import unittest


class TestMetrics(unittest.TestCase):
    def test_control(self):
        with tempfile.TemporaryDirectory() as d:
            folder=Path(d)
            names='normal repeat odd large bounce quiet bypass levels imd hf resonance'.split()
            with (folder/'runs.csv').open('w',newline='') as stream:
                w=csv.writer(stream)
                w.writerow(['test','hz','block','latency','cpu_pct','max_us','parameter'])
                for rate in [44100,48000,96000]:
                    for key in [s+str(rate) for s in ('pulse','tone','mix')]+(names if rate==48000 else []):
                        w.writerow([key,rate,256,0,1,1,'-'])
                        n=rate*(5 if key=='levels' else 1)
                        a=np.zeros((n,4),dtype='<f4')
                        if key=='bypass' or key.startswith('pulse'):
                            a[rate//4,0]=.25
                        elif key!='quiet':
                            a[:,0]=.1*np.sin(2*np.pi*np.arange(n)*(6300 if key=='hf' else 1000)/rate)
                        a[:,2:]=a[:,:2]
                        if key=='odd':a[:,2:]*=.5
                        a.tofile(folder/(key+'.f32'))
            m=evaluate(folder)
            self.assertEqual(list(observations(m)),['odd'])
            self.assertAlmostEqual(m['odd_null_db'],-6.0206,places=3)
            self.assertLess(m['hf_residual_dbc'],-120)
            self.assertEqual(m['bypass_samples'],0)
            self.assertEqual(m['tone_44100_db'],0)
            a[:]=np.nan
            a.tofile(folder/'normal.f32')
            with self.assertRaises(ValueError):
                evaluate(folder)


if __name__=='__main__':
    unittest.main()
