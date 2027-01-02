"""Exercise the actual Tk controls without opening a visible window or dialogs."""
from pathlib import Path
import runpy
import tempfile
import unittest
from unittest.mock import Mock, patch

try:
    import tkinter as tk
except ImportError:
    tk = None


@unittest.skipIf(tk is None, "Tk is not installed")
class MakerTests(unittest.TestCase):
    def setUp(self):
        try:
            self.window = tk.Tk()
        except tk.TclError as error:
            self.skipTest(str(error))
        self.window.withdraw()
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.base = Path(self.temp.name)

    def make(self, games):
        with patch("pal4_game_detection.detect_games", return_value=games):
            module = runpy.run_path(str(Path(__file__).with_name("pal4_data_maker.pyw")))
            maker = module["Maker"](self.window)
        self.addCleanup(maker.close)
        return maker

    def test_switch_and_package(self):
        games = [(name, self.base / name) for name in ("Steam", "方块游戏", "WeGame")]
        maker = self.make(games)
        maker.start = lambda action, output, cancel: action(None)
        data, save = Mock(), Mock()
        with patch.dict(maker.generate.__globals__, build_full=data, build_saves=save), \
                patch("tkinter.filedialog.asksaveasfilename", side_effect=lambda **kw: kw["initialfile"]):
            self.assertTrue(maker.save_entry.instate(["disabled"]))
            maker.create_button.invoke()
            data.assert_called_once_with(str(games[0][1]), "PAL4.pal4data", False, None, progress=None)
            maker.save_check.invoke()
            maker.saves_path.set("backup")
            maker.source_buttons[1].invoke()
            maker.create_button.invoke()
            data.assert_called_with(str(games[1][1]), "PAL4.pal4data", True, str(games[1][1] / "save"), progress=None)
            maker.kind_buttons[1].invoke()
            self.assertTrue(maker.save_check.instate(["disabled"]))
            maker.source_buttons[2].invoke()
            maker.create_button.invoke()
            save.assert_called_once_with(str(games[2][1] / "save"), "PAL4.pal4save", progress=None)
            maker.source_buttons[-1].invoke()
            maker.custom_path.set("custom")
            maker.kind_buttons[0].invoke()
            maker.saves_path.set("backup")
            maker.create_button.invoke()
            data.assert_called_with("custom", "PAL4.pal4data", True, "backup", progress=None)
            maker.source_buttons[0].invoke()
            maker.source_buttons[-1].invoke()
            self.assertEqual(maker.game_root(), "custom")
            self.assertEqual(maker.saves_path.get(), str(Path("custom/save")))

    def test_save_without_game(self):
        from pal4_data_package import verify
        maker = self.make([])
        self.assertTrue(maker.game_entry.instate(["!disabled"]))
        maker.custom_path.set("")
        maker.kind_buttons[1].invoke()
        (self.base / "01.dat").write_bytes(b"test")
        maker.saves_path.set(str(self.base))
        output = self.base / "test.pal4save"
        with patch("tkinter.filedialog.asksaveasfilename", return_value=str(output)):
            maker.create_button.invoke()
        self.assertTrue(maker.source_buttons[-1].instate(["disabled"]))
        maker.worker.join(5)
        self.assertFalse(maker.worker.is_alive())
        self.window.after_cancel(maker.poll_id)
        with patch("tkinter.messagebox.showinfo") as done, patch("tkinter.messagebox.showerror") as error:
            maker.poll()
            error.assert_not_called()
            done.assert_called_once()
        self.assertTrue(maker.save_check.instate(["disabled"]))
        self.assertTrue(maker.save_entry.instate(["!disabled"]))
        self.assertEqual(verify(output), (1, 1))


if __name__ == "__main__":
    unittest.main()
