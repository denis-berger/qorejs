// Reusable library module. Imported by esm-app.mjs.
export const APP_NAME = "qorejs-esm-demo";

export function formatNow() {
    return Qt.formatDateTime(new Date(), "yyyy-MM-dd hh:mm:ss");
}

export function readLine(path) {
    const f = new QFile(path);
    f.open(QIODevice.ReadOnly | QIODevice.Text);
    const line = f.readLine().toString().trim();
    f.close();
    return line;
}
