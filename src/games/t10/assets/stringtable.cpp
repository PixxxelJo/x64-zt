#include <std_include.hpp>
#include "stringtable.hpp"

namespace zonetool::t10
{
	namespace
	{
		template <typename Walk>
		void walk_column_data(Walk& walk, StringTableColumn& column)
		{
			auto& data = column.data;
			switch (column.type)
			{
			case 2:
			case 5:
			case 6:
			case 7:
			case 8:
			case 10:
			case 11:
				walk.keyed(data.qwords, column.uniqueCellCount, 7);
				break;
			case 3:
			case 9:
				walk.keyed(data.dwords, column.uniqueCellCount, 3);
				break;
			case 4:
				walk.keyed(data.bytes, column.uniqueCellCount, 0);
				break;
			default:
				if (const auto strings = walk.keyed(data.strings, column.uniqueCellCount, 7)) // sub_28ACEE0
				{
					for (auto i = 0; i < column.uniqueCellCount; i++)
					{
						walk.keyed_string(strings[i]);
					}
				}
				break;
			}
		}
	}

	template <typename Walk>
	void string_table::walk(Walk walk, StringTable& asset)
	{
		if (const auto columns = walk.keyed(asset.columns, asset.columnCount, 7)) // sub_28ACB60
		{
			for (auto i = 0; i < asset.columnCount; i++)
			{
				auto& column = columns[i];
				walk.keyed(column.unknown8, column.rowCount, 1);
				walk.keyed(column.unknown10, column.rowCount, 1);
				walk.keyed(column.unknown18, column.rowCount, 1);
				walk_column_data(walk, column);
			}
		}

		walk.keyed(asset.unknown10, asset.unknown10Count, 7);
	}

	template class walked_asset<string_table, StringTable, ASSET_TYPE_STRINGTABLE>;
}
