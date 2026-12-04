"""Create the new views with populated models; no fixture output is used."""
import os
os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
import sys
from pathlib import Path
from PySide6.QtCore import QObject, Property, Signal, Slot, QUrl
from PySide6.QtGui import QGuiApplication
from PySide6.QtQml import QQmlApplicationEngine

class Service(QObject):
    changed = Signal()
    groups = Property("QVariantList", lambda self: [{"id": 0, "name": "Movers", "heads": 4}], notify=changed)
    draft = Property("QVariantList", lambda self: [{"id": 1, "name": "Movers circle", "action": "Create", "locked": False}], notify=changed)
    status = Property(str, lambda self: "Review the draft", notify=changed)
    busy = Property(bool, lambda self: False, notify=changed)
    pages = Property("QVariantList", lambda self: [], notify=changed)
    rows = Property("QVariantList", lambda self: [{"mode": "1 channel", "channel": 1, "name": "Pan", "low": 0, "high": 255, "type": "Pan", "fine": False, "description": "Position", "page": 1, "source": "1 Pan 0-255 Position", "reviewed": False}], notify=changed)
    @Slot()
    def refresh(self): pass
    @Slot()
    def cancel(self): pass
    @Slot("QVariantMap", result=bool)
    def preview(self, recipe): return True
    @Slot(bool, result=bool)
    def apply(self, console): return True
    @Slot(int, bool)
    def setLocked(self, id, locked): pass
    @Slot(str, result="QVariantMap")
    def savedRecipe(self, id): return {}

app = QGuiApplication(sys.argv)
errors = []
root = Path(__file__).resolve().parents[2]
services = []
engines = []
for file in ["qmlui/qml/LiveShowGenerator.qml", "qmlui/qml/fixtureeditor/PdfFixtureImport.qml"]:
    engine = QQmlApplicationEngine()
    engine.warnings.connect(lambda warnings: errors.extend(str(w) for w in warnings))
    service = Service()
    services.append(service)
    context = engine.rootContext()
    context.setContextProperty("screenPixelDensity", 4)
    context.setContextProperty("UISettings", {"bgMedium": "#24242c"})
    for name in ["liveShowGenerator", "pdfImporter", "fixtureEditor"]:
        context.setContextProperty(name, service)
    engine.load(QUrl.fromLocalFile(str(root / file)))
    assert engine.rootObjects(), file
    obj = engine.rootObjects()[0]
    obj.setProperty("width", 1440)
    obj.setProperty("height", 900)
    for _ in range(5): app.processEvents()
    engines.append(engine)
if errors:
    raise AssertionError("\n".join(errors))
print("Both populated QML views instantiated without runtime warnings")
