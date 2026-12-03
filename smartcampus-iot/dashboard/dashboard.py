"""
dashboard.py — Página local del Smart Campus  ->  http://localhost:8000

Lee de SQL Server (tc1004b.dbo.prj) las lecturas que guarda Node-RED:
  /                     página (dashboard.html)
  /api/actual           último valor de cada sensor
  /api/historico?minutos=60   promedios por intervalo para las gráficas

Requisitos (una vez):   pip install flask pymssql
Ejecutar (PowerShell):  $env:SQL_PASSWORD="tu_contraseña"; python dashboard.py
La contraseña se lee de la variable SQL_PASSWORD; no se guarda en el código.
"""

import os
import sys
from datetime import datetime, timedelta, timezone
from pathlib import Path

import pymssql
from flask import Flask, jsonify, request, send_file

SQL = {
    "server": os.getenv("SQL_HOST", "localhost"),
    "port": int(os.getenv("SQL_PORT", "1433")),
    "user": os.getenv("SQL_USER", "SA"),
    "password": os.getenv("SQL_PASSWORD", ""),
    "database": "tc1004b",
    "login_timeout": 5,
}
PREFIJO = "smartcampus/%"           # solo lecturas del proyecto
PUERTO = 8000

# Último registro de cada sensor
CONSULTA_ACTUAL = """
SELECT p.sensor, p.value AS valor, p.[timestamp] AS t
FROM prj AS p
JOIN (SELECT sensor, MAX(id) AS id FROM prj WHERE sensor LIKE %(prefijo)s GROUP BY sensor) AS u
  ON u.id = p.id;
"""

# Promedio por intervalos de %(seg)s segundos (≈120 puntos por serie)
CONSULTA_HISTORICO = """
SELECT sensor,
       DATEADD(second, (DATEDIFF(second, '20260101', [timestamp]) / %(seg)s) * %(seg)s, '20260101') AS t,
       AVG(CAST(value AS float)) AS valor
FROM prj
WHERE sensor LIKE %(prefijo)s AND [timestamp] >= %(desde)s
GROUP BY sensor, DATEADD(second, (DATEDIFF(second, '20260101', [timestamp]) / %(seg)s) * %(seg)s, '20260101')
ORDER BY t;
"""

app = Flask(__name__)


def consultar(sql: str, params: dict) -> list[dict]:
    """Ejecuta una consulta y regresa las filas como diccionarios."""
    con = pymssql.connect(**SQL)
    try:
        cur = con.cursor(as_dict=True)
        cur.execute(sql, params)
        return cur.fetchall()
    finally:
        con.close()


def a_ms(t: datetime) -> int:
    """SQL guarda la hora en UTC (GETDATE del contenedor) -> milisegundos epoch."""
    return int(t.replace(tzinfo=timezone.utc).timestamp() * 1000)


def clave(sensor: str) -> str:
    """smartcampus/ubicacion1/esp32/temp -> ubicacion1/esp32/temp"""
    return sensor.removeprefix("smartcampus/")


@app.get("/")
def pagina():
    return send_file(Path(__file__).with_name("dashboard.html"))


@app.get("/api/actual")
def actual():
    try:
        filas = consultar(CONSULTA_ACTUAL, {"prefijo": PREFIJO})
    except Exception as e:  # SQL apagado, contraseña incorrecta, etc.
        return jsonify(error=str(e)), 500
    sensores = {clave(f["sensor"]): {"valor": f["valor"], "ts": a_ms(f["t"])} for f in filas}
    return jsonify(sensores=sensores, ahora=int(datetime.now(timezone.utc).timestamp() * 1000))


@app.get("/api/historico")
def historico():
    minutos = request.args.get("minutos", default=60, type=int)
    if not 1 <= minutos <= 10080:
        minutos = 60
    seg = max(10, round(minutos * 60 / 120))
    desde = datetime.now(timezone.utc).replace(tzinfo=None) - timedelta(minutes=minutos)
    try:
        filas = consultar(CONSULTA_HISTORICO, {"prefijo": PREFIJO, "seg": seg, "desde": desde})
    except Exception as e:
        return jsonify(error=str(e)), 500
    series: dict[str, list] = {}
    for f in filas:
        series.setdefault(clave(f["sensor"]), []).append({"x": a_ms(f["t"]), "y": round(f["valor"], 2)})
    return jsonify(minutos=minutos, intervalo_s=seg, series=series)


if __name__ == "__main__":
    if not SQL["password"]:
        sys.exit('Falta la contraseña. En PowerShell:  $env:SQL_PASSWORD="..."; python dashboard.py')
    try:
        consultar("SELECT 1 AS ok", {})
        print(f"[SQL] Conectado a {SQL['server']}:{SQL['port']} / {SQL['database']}")
    except Exception as e:
        sys.exit(f"[SQL] No se pudo conectar: {e}")
    print(f"Dashboard en http://localhost:{PUERTO}  (Ctrl+C para detener)")
    app.run(host="0.0.0.0", port=PUERTO)   # 0.0.0.0: también accesible desde el celular
