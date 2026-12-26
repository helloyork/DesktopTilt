# Builds without assuming a particular number of CPU cores.
param([string]$What='')
try { (Get-Process -Id $PID).PriorityClass = 'BelowNormal' } catch {}
& "$PSScriptRoot\build.cmd" $What; exit $LASTEXITCODE
