-- Read-only inventory; run on the isolated restored SQL instance.
-- Does not execute authentication or read user records.
SET NOCOUNT ON;
SELECT name, state_desc FROM sys.databases
WHERE name IN (N'PS_GameDefs', N'PS_GameData', N'PS_UserData')
ORDER BY name;

IF DB_ID(N'PS_UserData') IS NOT NULL
BEGIN
    SELECT s.name AS schema_name, p.name AS procedure_name
    FROM PS_UserData.sys.procedures AS p
    JOIN PS_UserData.sys.schemas AS s ON s.schema_id = p.schema_id
    WHERE LOWER(p.name) IN (N'usp_try_gamelogin_korea', N'usp_try_gamelogin3_r')
    ORDER BY s.name, p.name;
END
ELSE
    PRINT N'PS_UserData not restored or not visible';

SELECT s.name AS schema_name, o.name AS function_name, o.type_desc
FROM master.sys.objects AS o
JOIN master.sys.schemas AS s ON s.schema_id = o.schema_id
WHERE s.name = N'dbo' AND o.name = N'fn_md5';
-- Missing results can also indicate insufficient metadata permissions.
