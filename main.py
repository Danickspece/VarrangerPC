"""Arranger starter: MIDI monitor and basic chord display for Windows."""
import ctypes
from ctypes import wintypes
import tkinter as tk
from tkinter import ttk, messagebox

winmm = ctypes.WinDLL("winmm")
MIDIINPROC = ctypes.WINFUNCTYPE(None, wintypes.HANDLE, wintypes.UINT, wintypes.DWORD, wintypes.DWORD, wintypes.DWORD)


class MIDIINCAPS(ctypes.Structure):
    _fields_ = [("wMid", wintypes.WORD), ("wPid", wintypes.WORD), ("vDriverVersion", wintypes.UINT),
                ("szPname", wintypes.WCHAR * 32), ("dwSupport", wintypes.DWORD)]

NOTES = ("C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B")


def chord_name(pitches):
    if not pitches:
        return "—"
    pcs = {n % 12 for n in pitches}
    bass = min(pitches) % 12
    for root in sorted(pcs):
        intervals = {(n - root) % 12 for n in pcs}
        types = (({0, 4, 7}, ""), ({0, 3, 7}, "m"), ({0, 3, 6}, "dim"),
                 ({0, 4, 8}, "aug"), ({0, 7}, "5"), ({0, 5, 7}, "sus4"),
                 ({0, 2, 7}, "sus2"))
        for shape, suffix in types:
            if intervals == shape:
                name = NOTES[root] + suffix
                return name + ("/" + NOTES[bass] if bass != root else "")
    return "Acorde no identificado"


class ArrangerApp(tk.Tk):
    def __init__(self):
        super().__init__()
        self.title("Arranger — MIDI inicial")
        self.geometry("720x500")
        self.midi_in = None
        self.device_id = None
        self.callback = None
        self.active = set()
        self.running = False
        self._build()
        self.refresh_ports()

    def _build(self):
        root = ttk.Frame(self, padding=22)
        root.pack(fill="both", expand=True)
        ttk.Label(root, text="ARRANGER", font=("Segoe UI", 24, "bold")).pack(anchor="w")
        ttk.Label(root, text="Etapa 1 · Conexión MIDI y reconocimiento básico de acordes").pack(anchor="w", pady=(0, 22))
        row = ttk.Frame(root); row.pack(fill="x")
        ttk.Label(row, text="Teclado MIDI:").pack(side="left")
        self.port = tk.StringVar()
        self.combo = ttk.Combobox(row, textvariable=self.port, state="readonly", width=58)
        self.combo.pack(side="left", padx=8)
        ttk.Button(row, text="Buscar", command=self.refresh_ports).pack(side="left")
        self.connect_btn = ttk.Button(root, text="Conectar", command=self.toggle)
        self.connect_btn.pack(anchor="w", pady=12)
        self.status = tk.StringVar(value="Desconectado")
        ttk.Label(root, textvariable=self.status).pack(anchor="w")
        box = ttk.LabelFrame(root, text="Detección en vivo", padding=16)
        box.pack(fill="x", pady=20)
        ttk.Label(box, text="Acorde", font=("Segoe UI", 11)).pack(anchor="w")
        self.chord = tk.StringVar(value="—")
        ttk.Label(box, textvariable=self.chord, font=("Segoe UI", 32, "bold")).pack(anchor="w")
        ttk.Label(box, text="Notas activas").pack(anchor="w", pady=(8, 0))
        self.notes = tk.StringVar(value="—")
        ttk.Label(box, textvariable=self.notes, font=("Segoe UI", 14)).pack(anchor="w")
        ttk.Label(root, text="Conecta el WK-200 por USB y selecciónalo. Esta versión solo recibe MIDI; aún no reproduce estilos ni audio.", wraplength=650).pack(anchor="w", pady=4)

    def refresh_ports(self):
        try:
            count = winmm.midiInGetNumDevs()
            names = []
            self.device_ids = {}
            for i in range(count):
                caps = MIDIINCAPS()
                if winmm.midiInGetDevCapsW(i, ctypes.byref(caps), ctypes.sizeof(caps)) == 0:
                    names.append(caps.szPname)
                    self.device_ids[caps.szPname] = i
            self.combo["values"] = names
            if names and not self.port.get(): self.port.set(names[0])
            self.status.set(f"Se encontraron {len(names)} entradas MIDI")
        except Exception as e:
            self.status.set(f"Error al buscar MIDI: {e}")

    def toggle(self):
        if self.midi_in:
            self.running = False
            try: self.midi_in.close()
            except Exception: pass
            self.midi_in = None
            self.connect_btn.config(text="Conectar")
            self.status.set("Desconectado")
            return
        name = self.port.get()
        if not name:
            messagebox.showinfo("Sin dispositivo", "Pulsa Buscar y conecta el teclado USB MIDI.")
            return
        try:
            self.device_id = self.device_ids[name]
            handle = wintypes.HANDLE()
            def on_midi(_handle, message, _instance, param1, _param2):
                if message == 0x3C3:  # MIM_DATA: packed MIDI short message
                    status = param1 & 0xFF
                    note = (param1 >> 8) & 0x7F
                    velocity = (param1 >> 16) & 0x7F
                    kind = status & 0xF0
                    if kind == 0x90 and velocity:
                        self.after(0, lambda n=note: self.active.add(n))
                    elif kind == 0x80 or (kind == 0x90 and velocity == 0):
                        self.after(0, lambda n=note: self.active.discard(n))
            self.callback = MIDIINPROC(on_midi)
            result = winmm.midiInOpen(ctypes.byref(handle), self.device_id, self.callback, 0, 0x30000)
            if result != 0: raise OSError(f"Windows MIDI error {result}")
            self.midi_in = handle
            result = winmm.midiInStart(self.midi_in)
            if result != 0: raise OSError(f"Windows MIDI start error {result}")
            self.running = True
            self.connect_btn.config(text="Desconectar")
            self.status.set(f"Conectado: {name} · toca algunas notas")
            self.after(10, self.poll)
        except Exception as e:
            messagebox.showerror("No se pudo conectar", str(e))

    def poll(self):
        if not self.running or not self.midi_in: return
        try:
            ordered = sorted(self.active)
            self.notes.set("  ".join(f"{NOTES[n % 12]}{n // 12 - 1}" for n in ordered) or "—")
            self.chord.set(chord_name(ordered))
        except Exception as e:
            self.status.set(f"Error MIDI: {e}")
        self.after(50, self.poll)


if __name__ == "__main__":
    ArrangerApp().mainloop()
