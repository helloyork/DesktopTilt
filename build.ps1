# Builds only; keeps off physical core 0 and below normal priority.
param([string]$What='')
$p = Get-Process -Id $PID; $p.ProcessorAffinity = 0xFFFFFC; $p.PriorityClass = 'BelowNormal'
& "$PSScriptRoot\build.cmd" $What; exit $LASTEXITCODE
