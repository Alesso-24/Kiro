# Kiro portatil: detecta la XIAO sola, lee el USB y la muestra en el navegador. Solo usa lo que ya trae Windows.
param([switch]$SinNavegador)
$ErrorActionPreference = 'Stop'
$aqui = Split-Path -Parent $MyInvocation.MyCommand.Path
$html = [IO.File]::ReadAllBytes((Join-Path $aqui 'Kiro_Portatil.html'))

$servidor = $null
foreach ($p in 8766..8780) {
  try { $servidor = New-Object Net.Sockets.TcpListener ([Net.IPAddress]::Loopback), $p; $servidor.Start(); $puertoWeb = $p; break } catch { $servidor = $null }
}
if (-not $servidor) { Write-Host 'No pude abrir el servidor local.'; Read-Host 'Enter para salir'; exit 1 }
$url = "http://127.0.0.1:$puertoWeb/"
Write-Host "KIRO abierto en $url"
Write-Host 'Deja esta ventana abierta. Cierrala para salir.'
if (-not $SinNavegador) { Start-Process $url }

function Busca-Xiao {
  try {
    $d = Get-CimInstance Win32_PnPEntity -Filter "PNPDeviceID LIKE '%VID[_]2886%' OR PNPDeviceID LIKE '%VID[_]2E8A%'" |
      Where-Object { $_.Name -match '\((COM\d+)\)' } | Select-Object -First 1
    if ($d -and $d.Name -match '\((COM\d+)\)') { return $Matches[1] }
  } catch {}
  return $null
}
function Envia($flujo, [string]$texto) { $b = [Text.Encoding]::UTF8.GetBytes($texto); $flujo.Write($b, 0, $b.Length) }

$serie = $null; $resto = ''; $oyentes = New-Object Collections.ArrayList; $nuevos = New-Object Collections.ArrayList
$tBusca = [DateTime]::MinValue; $tAviso = [DateTime]::MinValue; $tDato = [DateTime]::Now; $estado = 'buscando la XIAO por USB...'
while ($true) {
  $ahora = [DateTime]::Now
  # --- navegador
  while ($servidor.Pending()) { $c = $servidor.AcceptTcpClient(); $c.SendTimeout = 500; [void]$nuevos.Add(@{ c = $c; t = $ahora }) }
  foreach ($n in @($nuevos)) {
    try {
      $f = $n.c.GetStream()
      if (-not $f.DataAvailable) { if (($ahora - $n.t).TotalSeconds -gt 20) { $n.c.Close(); $nuevos.Remove($n) }; continue }
      $buf = New-Object byte[] 8192; $k = $f.Read($buf, 0, $buf.Length); $req = [Text.Encoding]::ASCII.GetString($buf, 0, $k)
      $ruta = ($req -split ' ')[1]
      $nuevos.Remove($n)
      if ($ruta -eq '/imu') {
        Envia $f "HTTP/1.1 200 OK`r`nContent-Type: text/event-stream`r`nCache-Control: no-store`r`nConnection: keep-alive`r`n`r`n"
        Envia $f "data: E $estado`n`n"; [void]$oyentes.Add(@{ c = $n.c; f = $f })
        continue
      }
      if ($ruta -match '^/cmd\?c=(P|v|n|%20)$') {
        $cmd = [Uri]::UnescapeDataString($Matches[1]); if ($serie) { try { $serie.Write($cmd) } catch {} }
        Envia $f "HTTP/1.1 204 No Content`r`nConnection: close`r`n`r`n"
      } elseif ($ruta -eq '/' -or $ruta -like '/#*') {
        Envia $f "HTTP/1.1 200 OK`r`nContent-Type: text/html; charset=utf-8`r`nContent-Length: $($html.Length)`r`nCache-Control: no-store`r`nConnection: close`r`n`r`n"
        $n.c.SendTimeout = 5000; $f.Write($html, 0, $html.Length)
      } else { Envia $f "HTTP/1.1 404 Not Found`r`nContent-Length: 0`r`nConnection: close`r`n`r`n" }
      $f.Flush(); $n.c.Close()
    } catch { try { $n.c.Close() } catch {}; $nuevos.Remove($n) }
  }
  # --- placa
  $salida = New-Object Text.StringBuilder
  if (-not $serie) {
    if (($ahora - $tBusca).TotalSeconds -ge 2) {
      $tBusca = $ahora; $com = Busca-Xiao
      if ($com) {
        try {
          $serie = New-Object IO.Ports.SerialPort $com, 115200; $serie.DtrEnable = $true; $serie.RtsEnable = $true; $serie.ReadTimeout = 200; $serie.WriteTimeout = 500; $serie.Open()
          $estado = "XIAO encontrada en $com"; $resto = ''; $tDato = $ahora; Write-Host $estado
        } catch { $serie = $null; $estado = "$com esta ocupado: cierra Arduino u otras pestanas de Kiro" }
      } else { $estado = 'buscando la XIAO por USB (conectala)...' }
      if (-not $serie) { [void]$salida.Append("data: E $estado`n`n") }
    }
  } else {
    try {
      $resto += $serie.ReadExisting()
      $partes = $resto -split "`n"; $resto = $partes[-1]
      for ($i = 0; $i -lt $partes.Length - 1; $i++) {
        $l = $partes[$i].Trim()
        if ($l.StartsWith('A ') -or $l.StartsWith('SALUD') -or $l.StartsWith('ALERTA')) { [void]$salida.Append("data: $l`n`n"); $tDato = $ahora }
      }
      if (($ahora - $tDato).TotalSeconds -gt 4) { throw 'sin datos' }
    } catch {
      try { $serie.Close() } catch {}; $serie = $null; $estado = 'XIAO desconectada, la sigo buscando...'; Write-Host $estado
      [void]$salida.Append("data: E $estado`n`n")
    }
  }
  if (($ahora - $tAviso).TotalSeconds -ge 3) { $tAviso = $ahora; [void]$salida.Append(": vivo`n`n") }
  if ($salida.Length) {
    foreach ($o in @($oyentes)) { try { Envia $o.f $salida.ToString(); $o.f.Flush() } catch { try { $o.c.Close() } catch {}; $oyentes.Remove($o) } }
  }
  Start-Sleep -Milliseconds 12
}
