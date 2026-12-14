-- Metadata only. Run against an authorized isolated restore, not production.
USE PS_UserData;
SET NOCOUNT ON;
DECLARE @account_object int = OBJECT_ID(N'dbo.Users_Master', N'U');
IF @account_object IS NULL THROW 50001, 'Users_Master missing or not visible', 1;
SELECT c.column_id, c.name, t.name AS type_name, c.max_length, c.precision, c.scale,
       c.is_nullable, c.is_identity, c.is_computed, c.collation_name,
       CASE WHEN c.default_object_id <> 0 THEN 1 ELSE 0 END AS has_default
FROM sys.columns AS c JOIN sys.types AS t ON t.user_type_id = c.user_type_id
WHERE c.object_id = @account_object ORDER BY c.column_id;
SELECT i.name, i.is_primary_key, i.is_unique, ic.key_ordinal, c.name AS column_name
FROM sys.indexes AS i JOIN sys.index_columns AS ic
ON i.object_id = ic.object_id AND i.index_id = ic.index_id
JOIN sys.columns AS c ON ic.object_id = c.object_id AND ic.column_id = c.column_id
WHERE i.object_id = @account_object AND ic.key_ordinal > 0
ORDER BY i.index_id, ic.key_ordinal;
SELECT name, is_disabled, is_instead_of_trigger FROM sys.triggers WHERE parent_id = @account_object;
SELECT name, is_disabled, is_not_trusted FROM sys.check_constraints WHERE parent_object_id = @account_object;
SELECT name, is_disabled, is_not_trusted FROM sys.foreign_keys
WHERE parent_object_id = @account_object OR referenced_object_id = @account_object;
-- No user rows, passwords, or stored procedure definitions are exported.
