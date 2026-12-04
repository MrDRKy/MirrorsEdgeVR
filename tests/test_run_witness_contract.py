from pathlib import Path
import unittest

class RunWitnessContract(unittest.TestCase):
    def test_speed_drop_witness_exposes_input_actual_output_and_collision(self):
        source = (Path(__file__).resolve().parents[1] / 'game' / 'drive_service.hpp').read_text(encoding='utf-8')
        self.assertIn('MevrGameLog("[speed-drop-witness]', source, 'speed-drop witness is missing')
        start = source.index('MevrGameLog("[speed-drop-witness]')
        end = source.index(';', start)
        witness = source[start:end]
        for field in ('in.stickL[0]', 'in.stickL[1]', 'obs.vx', 'obs.vz', 'o.vel.x', 'o.vel.z', 'groundBlocked()', 'sinceGroundBlock()', 'groundBlockNx()', 'groundBlockNz()', 'ownsVelocity()'):
            with self.subTest(field=field): self.assertIn(field, witness)
        self.assertIn('if (pk >= 4.5', source[source.index('// Проба [speed-drop]'):start])

    def test_opt_in_records_both_mail_and_core_without_silent_quiet_loss(self):
        root = Path(__file__).resolve().parents[1]
        src = (root / "game" / "drive_service.hpp").read_text(encoding="utf-8")
        proxy = (root / "game" / "d3d9_proxy.cpp").read_text(encoding="utf-8")
        self.assertIn('std::getenv("MEVR_RUN_DIAG")', src)
        pre = src.index('MevrGameLog("[run-witness-pre]')
        step = src.index('core_->step(in, obs)')
        post = src.index('MevrGameLog("[run-witness-post]')
        write = src.index('MevrGameLog("[run-witness-write]')
        self.assertLess(pre, step); self.assertLess(step, post); self.assertLess(post, write)
        self.assertIn('read_ok=%d have=%d', src[pre:step])
        self.assertIn('actual_pre_vel=', src[post:write])
        self.assertIn('preScale=', src[post:write])
        self.assertIn('g_quiet && !runWitness', proxy)
        self.assertIn('witnessFile.Write(b)', proxy)

if __name__ == '__main__': unittest.main()
