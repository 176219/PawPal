Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName System.Drawing
$ErrorActionPreference='Stop'
$path=Join-Path $PSScriptRoot '..\pawpal_v3\wifi_local.h'
$form=New-Object Windows.Forms.Form
$form.Text='PawPal v3 | Main ESP32 Wi-Fi'
$form.ClientSize=New-Object Drawing.Size(450,255)
$form.StartPosition='CenterScreen'
$form.TopMost=$true
$form.FormBorderStyle='FixedDialog'
$form.MaximizeBox=$false
function Add-Field($kind,$label,$x,$y,$w,$h) {
  $c=New-Object "Windows.Forms.$kind"
  $c.SetBounds($x,$y,$w,$h)
  $c.Text=$label
  $form.Controls.Add($c)
  return $c
}
$null=Add-Field Label '2.4 GHz network name (SSID)' 18 15 410 20
$ssid=Add-Field TextBox '' 18 36 410 24
$null=Add-Field Label 'Wi-Fi password' 18 72 410 20
$pass=Add-Field TextBox '' 18 94 410 24
$pass.UseSystemPasswordChar=$true
$null=Add-Field Label 'Saves to a private local build file on this PC. No board upload.' 18 132 410 38
$errorLabel=Add-Field Label '' 18 168 410 26
$errorLabel.ForeColor=[Drawing.Color]::Firebrick
$cancel=Add-Field Button 'Cancel' 190 204 105 32
$save=Add-Field Button 'Save locally' 304 204 124 32
$form.AcceptButton=$save
$form.CancelButton=$cancel
$cancel.DialogResult='Cancel'
function Convert-Bytes($value) {
  return (([Text.Encoding]::UTF8.GetBytes($value) | ForEach-Object {'\x{0:X2}' -f $_}) -join '')
}
$save.Add_Click({
  $n=[Text.Encoding]::UTF8.GetByteCount($ssid.Text)
  $m=[Text.Encoding]::UTF8.GetByteCount($pass.Text)
  if($n -lt 1 -or $n -gt 32){$errorLabel.Text='Enter an SSID of 1 to 32 bytes.';return}
  if($m -lt 8 -or ($m -gt 63 -and $pass.Text -notmatch '^[0-9a-fA-F]{64}$')){$errorLabel.Text='Enter 8 to 63 bytes or a 64-digit hex key.';return}
  $body='#pragma once'+[Environment]::NewLine+'static const char LOCAL_SSID[] = "'+(Convert-Bytes $ssid.Text)+'";'+[Environment]::NewLine+'static const char LOCAL_PASS[] = "'+(Convert-Bytes $pass.Text)+'";'+[Environment]::NewLine
  [IO.File]::WriteAllText($path,$body,[Text.Encoding]::ASCII)
  $form.DialogResult='OK'
  $form.Close()
})
try { $form.ShowDialog().ToString() } finally { $form.Dispose() }
