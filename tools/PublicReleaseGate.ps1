function Get-PublicSensitiveMatches([string]$Content) {
    [regex]::Matches($Content, '(?i)C:\\Projects|C:\\Users|Dima|dmitry|khabarov|dreamvr|[A-Z0-9._%+-]+@[A-Z0-9.-]+\.[A-Z]{2,}|token|api_key|secret')
}
