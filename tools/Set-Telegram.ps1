Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName System.Drawing
$ErrorActionPreference='Stop'
$path=Join-Path $PSScriptRoot '..\pawpal_v3\secrets.h'
$form=New-Object Windows.Forms.Form
$form.Text='PawPal v3 | Telegram setup'
$form.ClientSize=New-Object Drawing.Size(450,285)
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
$null=Add-Field Label 'Telegram bot token from @BotFather' 18 15 410 20
$token=Add-Field TextBox '' 18 36 410 24
$token.UseSystemPasswordChar=$true
$null=Add-Field Label 'Your private numeric chat ID (leave blank for pairing)' 18 72 410 20
$chat=Add-Field TextBox '' 18 94 410 24
$null=Add-Field Label 'Saved on this PC in a Git-ignored file. Keep the file private.' 18 135 415 38
$err=Add-Field Label '' 18 174 410 40
$err.ForeColor=[Drawing.Color]::Firebrick
$cancel=Add-Field Button 'Cancel' 190 222 105 32
$save=Add-Field Button 'Save locally' 304 222 124 32
$form.AcceptButton=$save
$form.CancelButton=$cancel
$cancel.DialogResult='Cancel'
$save.Add_Click({
  $t=$token.Text.Trim()
  $id=$chat.Text.Trim()
  if($t -notmatch '^[0-9]{5,16}:[A-Za-z0-9_-]{30,80}$'){$err.Text='Check the token format.';return}
  if($id -and $id -notmatch '^[1-9][0-9]{3,15}$'){$err.Text='Use a private chat ID or leave blank.';return}
  $body='#pragma once'+[Environment]::NewLine+'static const char BOT_TOKEN[] = "'+$t+'";'+[Environment]::NewLine+'static const char CHAT_ID[] = "'+$id+'";'+[Environment]::NewLine
  [IO.File]::WriteAllText($path,$body,[Text.Encoding]::ASCII)
  $form.DialogResult='OK'
  $form.Close()
})
try { $form.ShowDialog().ToString() } finally { $form.Dispose() }
