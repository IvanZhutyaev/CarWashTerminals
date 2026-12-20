#include "array_t.h"

namespace cm {

	array_t::array_t() : IComplexType(ARRAY_T) {
	}

	void array_t::append(std::unique_ptr<IType> value) {
		if (!value) throw std::invalid_argument("Null configuration node");
		value->setKey(IType::intToString(length()));
		m_value.push_back(std::move(value));
	}

	IType *array_t::value(int id) {
		if (id < 0 || id >= length())
			throwOutOfRange(intToString(id));
		return m_value.at(id).get();
	}

	int array_t::length() {
		return m_value.size();
	}
	
	std::string array_t::symBegin() {
		return SYM_BEGIN();
	}

	std::string array_t::symEnd() {
		return SYM_END();
	}

	bool array_t::needKey() {
		return NEED_KEY();
	}

	void array_t::append(std::string, std::unique_ptr<IType> value) {
		append(std::move(value));
	}

	IType *array_t::value(std::string id) {
		return value(IType::stringToInt(id));
	}

	array_t *array_t::toArray() {
		return this;
	}

	object_t *array_t::toObject() {
		throwBadCast(OBJECT_T);
		return nullptr;
	}

}

